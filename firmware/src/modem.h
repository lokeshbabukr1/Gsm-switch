/* A7670C life cycle: power, network, SMS, MQTT over TLS (ICD sections 3, 5, 6, 8). */
#ifndef MODEM_H
#define MODEM_H
#include <stdint.h>

enum { LED_NONET = 0, LED_SMSONLY, LED_ONLINE };

void    modem_task(void);      /* one step of the state machine; call from the main loop */
uint8_t modem_led(void);       /* LED_* for the status LED */
uint8_t modem_mqtt_up(void);
#endif
