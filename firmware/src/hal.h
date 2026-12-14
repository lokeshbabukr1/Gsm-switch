/* Hardware abstraction. hal_ch32v003.c implements it on the Rev D.6 board;
 * test/sim_hal.c implements it on a PC with a simulated A7670C for testing. */
#ifndef HAL_H
#define HAL_H
#include <stdint.h>

/* Rev D.6 pin map (Hardware Design Document, "MCU pin map"):
 *   CH1..CH4  PC3..PC6  high = triac ON (NPN -> opto LED); 10k pull-downs keep OFF in reset
 *   LED D2    PC1       high = on
 *   UART      PD5 TX / PD6 RX, 115200 8N1 through the Q7/Q8 level shifter
 *   PWR_EN    PA1       high = modem VBAT on (R53 pull-up); low = hard power cut
 *   PWRKEY    PD4       high = Q6 on = PWRKEY pulled low ("pressed")
 *   SWIO      PD1       WCH-LinkE programming pads J3                                   */

void     hal_init(void);                 /* clocks, GPIO (all loads OFF), UART+DMA, tick, watchdog */
uint32_t hal_ms(void);                   /* ms since boot (wraps after 49 days; use differences) */
uint32_t hal_sec(void);                  /* seconds since boot (does not wrap in practice) */
void     hal_delay_ms(uint32_t ms);      /* busy wait, feeds the watchdog */
void     hal_wdt_feed(void);
void     hal_reset(void);

int      hal_uart_getc(void);            /* next received byte, or -1 */
void     hal_uart_write(const char *s, uint16_t n);

void     hal_out(uint8_t ch, uint8_t on);/* ch 0..3 */
void     hal_led(uint8_t on);
void     hal_modem_power(uint8_t on);
void     hal_pwrkey(uint8_t pressed);

/* Persistent storage: STORE_PAGES pages of 64 bytes at the end of flash. */
#define STORE_PAGES 16
#define STORE_PAGE_SIZE 64
const uint8_t *hal_store_page(uint8_t i);
int      hal_store_write(uint8_t i, const uint8_t *data64);   /* erase + program; 0 = ok */

#endif
