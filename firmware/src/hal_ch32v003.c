/* Rev D.6 board support: CH32V003F4P6 at 48 MHz (HSI x2 PLL), register level, no interrupts.
 * Register names come from ch32fun's ch32v003hw.h (MIT licence, github.com/cnlohr/ch32fun). */
#include "funconfig.h"
#include "ch32fun.h"
#include "hal.h"

#define STORE_BASE   0x08003C00u        /* last 1 KB of the 16 KB flash (linker keeps code below) */
#define RX_SIZE      256                /* DMA ring for modem -> MCU bytes */

static volatile uint8_t rx_ring[RX_SIZE];
static uint16_t rx_tail;
static uint32_t tick_last, tick_acc, ms_now, ms_in_sec, sec_now;

/* GPIO helper: mode nibble into CFGLR (pins 0..7) */
static void pin_mode(GPIO_TypeDef *port, uint8_t pin, uint32_t mode)
{
    port->CFGLR = (port->CFGLR & ~(0xFu << (4 * pin))) | (mode << (4 * pin));
}
#define OUT_PP   (GPIO_Speed_2MHz | GPIO_CNF_OUT_PP)
#define OUT_AF   (GPIO_Speed_10MHz | GPIO_CNF_OUT_PP_AF)
#define IN_PU    (GPIO_CNF_IN_PUPD)

static void clock_init(void)
{
    FLASH->ACTLR = FLASH_ACTLR_LATENCY_1;                       /* > 24 MHz needs 1 wait state */
    RCC->CFGR0 = RCC_HPRE_DIV1 | RCC_PLLSRC_HSI_Mul2;           /* 24 MHz HSI x 2 */
    RCC->CTLR = RCC_HSION | RCC_PLLON | (16u << 3);             /* HSITRIM default */
    while (!(RCC->CTLR & RCC_PLLRDY)) {}
    RCC->CFGR0 = (RCC->CFGR0 & ~(uint32_t)0x03) | RCC_SW_PLL;
    while ((RCC->CFGR0 & RCC_SWS) != 0x08) {}
}

void hal_init(void)
{
    clock_init();
    RCC->APB2PCENR |= RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOC | RCC_APB2Periph_GPIOD |
                      RCC_APB2Periph_AFIO | RCC_APB2Periph_USART1;
    RCC->AHBPCENR |= RCC_AHBPeriph_DMA1;

    /* outputs: set the level BEFORE switching the pin to output, so loads never glitch ON */
    GPIOC->BCR = (1u << 1) | (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6);   /* LED + CH1..4 low */
    pin_mode(GPIOC, 1, OUT_PP);
    for (uint8_t p = 3; p <= 6; p++) pin_mode(GPIOC, p, OUT_PP);

    GPIOA->BSHR = 1u << 1;              /* PA1 PWR_EN high: modem powered (same as R53 default) */
    pin_mode(GPIOA, 1, OUT_PP);
    GPIOD->BCR = 1u << 4;               /* PD4 low: PWRKEY released */
    pin_mode(GPIOD, 4, OUT_PP);

    /* USART1: PD5 TX, PD6 RX (default mapping), 115200 8N1, RX by circular DMA */
    pin_mode(GPIOD, 5, OUT_AF);
    GPIOD->BSHR = 1u << 6;
    pin_mode(GPIOD, 6, IN_PU);
    USART1->BRR = (48000000u + 115200u / 2) / 115200u;          /* 417 */
    USART1->CTLR2 = 0;
    USART1->CTLR3 = USART_CTLR3_DMAR;
    USART1->CTLR1 = USART_CTLR1_TE | USART_CTLR1_RE | USART_CTLR1_UE;

    DMA1_Channel5->CFGR = 0;
    DMA1_Channel5->PADDR = (uint32_t)&USART1->DATAR;
    DMA1_Channel5->MADDR = (uint32_t)rx_ring;
    DMA1_Channel5->CNTR = RX_SIZE;
    DMA1_Channel5->CFGR = DMA_CFGR1_MINC | DMA_CFGR1_CIRC | DMA_CFGR1_PL | DMA_CFGR1_EN;

    /* SysTick free-running at HCLK/8 = 6 MHz, polled (no interrupt) */
    SysTick->CNT = 0;
    SysTick->CTLR = SYSTICK_CTLR_STE;
    tick_last = 0;

    /* independent watchdog: LSI 128 kHz / 256, reload 4095 -> about 8 s */
    IWDG->CTLR = IWDG_WriteAccess_Enable;
    IWDG->PSCR = IWDG_Prescaler_256;
    IWDG->RLDR = 0x0FFF;
    IWDG->CTLR = CTLR_KEY_Reload;
    IWDG->CTLR = CTLR_KEY_Enable;
}

uint32_t hal_ms(void)
{
    uint32_t c = SysTick->CNT;
    tick_acc += c - tick_last;          /* unsigned difference handles the 32-bit wrap */
    tick_last = c;
    if (tick_acc >= 6000) {
        uint32_t ms = tick_acc / 6000;
        tick_acc -= ms * 6000;
        ms_now += ms;
        ms_in_sec += ms;
        if (ms_in_sec >= 1000) { sec_now += ms_in_sec / 1000; ms_in_sec %= 1000; }
    }
    return ms_now;
}

uint32_t hal_sec(void) { hal_ms(); return sec_now; }

void hal_wdt_feed(void) { IWDG->CTLR = CTLR_KEY_Reload; }

void hal_delay_ms(uint32_t ms)
{
    uint32_t t0 = hal_ms();
    while (hal_ms() - t0 < ms) hal_wdt_feed();
}

void hal_reset(void) { NVIC_SystemReset(); for (;;) {} }

int hal_uart_getc(void)
{
    uint16_t head = (uint16_t)(RX_SIZE - DMA1_Channel5->CNTR);
    if (head >= RX_SIZE) head = 0;
    if (head == rx_tail) return -1;
    uint8_t c = rx_ring[rx_tail];
    rx_tail = (uint16_t)((rx_tail + 1) % RX_SIZE);
    return c;
}

void hal_uart_write(const char *s, uint16_t n)
{
    while (n--) {
        while (!(USART1->STATR & USART_FLAG_TXE)) {}
        USART1->DATAR = (uint8_t)*s++;
    }
    while (!(USART1->STATR & USART_FLAG_TC)) {}
}

void hal_out(uint8_t ch, uint8_t on)
{
    if (ch > 3) return;
    uint32_t bit = 1u << (3 + ch);              /* CH1..CH4 = PC3..PC6 */
    if (on) GPIOC->BSHR = bit; else GPIOC->BCR = bit;
}

void hal_led(uint8_t on)        { if (on) GPIOC->BSHR = 1u << 1; else GPIOC->BCR = 1u << 1; }
void hal_modem_power(uint8_t on){ if (on) GPIOA->BSHR = 1u << 1; else GPIOA->BCR = 1u << 1; }
void hal_pwrkey(uint8_t press)  { if (press) GPIOD->BSHR = 1u << 4; else GPIOD->BCR = 1u << 4; }

/* ---------------------------------------------------------------- flash --- */

const uint8_t *hal_store_page(uint8_t i) { return (const uint8_t *)(STORE_BASE + 64u * i); }

int hal_store_write(uint8_t i, const uint8_t *data)
{
    volatile uint32_t *dst = (volatile uint32_t *)(STORE_BASE + 64u * i);

    FLASH->KEYR = FLASH_KEY1;     FLASH->KEYR = FLASH_KEY2;
    FLASH->MODEKEYR = FLASH_KEY1; FLASH->MODEKEYR = FLASH_KEY2;

    FLASH->CTLR = CR_PAGE_ER;                         /* 64-byte fast page erase */
    FLASH->ADDR = (uint32_t)dst;
    FLASH->CTLR = CR_STRT_Set | CR_PAGE_ER;
    while (FLASH->STATR & FLASH_STATR_BSY) {}

    FLASH->CTLR = CR_PAGE_PG;                         /* 64-byte fast page program */
    FLASH->CTLR = CR_BUF_RST | CR_PAGE_PG;
    FLASH->ADDR = (uint32_t)dst;
    while (FLASH->STATR & FLASH_STATR_BSY) {}
    for (uint8_t k = 0; k < 16; k++) {
        const uint8_t *b = data + 4 * k;           /* byte-wise: source may be unaligned */
        dst[k] = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
        FLASH->CTLR = CR_PAGE_PG | CR_BUF_LOAD;
        while (FLASH->STATR & FLASH_STATR_BSY) {}
    }
    FLASH->CTLR = CR_PAGE_PG | CR_STRT_Set;
    while (FLASH->STATR & FLASH_STATR_BSY) {}

    FLASH->CTLR = CR_LOCK_Set;                        /* lock again */
    for (uint8_t k = 0; k < 64; k++) if (((const volatile uint8_t *)dst)[k] != data[k]) return -1;
    return 0;
}
