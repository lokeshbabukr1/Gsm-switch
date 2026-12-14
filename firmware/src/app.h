/* Command handling shared by MQTT and SMS: PIN, lockout, duplicate rid, outputs, storage. */
#ifndef APP_H
#define APP_H
#include <stdint.h>

extern int16_t g_rssi;            /* dBm from AT+CSQ, 99 = unknown (ICD 4.2) */
extern uint8_t g_publish_needed;  /* outputs changed outside an MQTT command -> publish state */
extern uint8_t g_id_changed;      /* device id changed by SMS -> MQTT must reconnect */

void    app_init(void);           /* load settings, all OFF, then restore (staggered) */
void    app_poll(void);           /* deferred flash save (max once per SAVE_MIN_MS) */
uint8_t app_sw(void);

/* MQTT command payload -> JSON reply in out (always produces a reply).
 * truncated = payload did not fit: answered with err OP (rid kept if it was readable) */
void    app_mqtt(const char *payload, uint8_t truncated, char *out, uint16_t cap);
/* SMS from sender -> reply text in out; returns 0 when no reply must be sent */
int     app_sms(const char *sender, const char *text, char *out, uint16_t cap);
/* unsolicited state JSON (no rid) */
void    app_state_json(char *out, uint16_t cap);
#endif
