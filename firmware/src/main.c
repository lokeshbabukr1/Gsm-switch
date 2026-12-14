/* GSM Switch Rev D.6 firmware - CH32V003F4P6 + SIMCom A7670C.
 * Main loop: no interrupts; UART RX runs on circular DMA, time from SysTick. */
#include "hal.h"
#include "at.h"
#include "app.h"
#include "modem.h"

static void led_task(void)
{
    uint32_t t = hal_ms();
    switch (modem_led()) {
    case LED_NONET:   hal_led((t / 150) & 1); break;                 /* fast blink: no network   */
    case LED_SMSONLY: hal_led((t / 1000) & 1); break;                /* 1 s blink: SMS only      */
    default:          hal_led((t % 3000) >= 150); break;             /* on, short dip: 4G online */
    }
}

void main_step(void)
{
    hal_wdt_feed();
    at_poll();
    modem_task();
    app_poll();
    led_task();
}

#ifndef HOST_TEST
int main(void)
{
    hal_init();          /* loads stay OFF: pull-downs + outputs driven low first */
    app_init();          /* restore last state (staggered) */
    for (;;) main_step();
}
#endif
