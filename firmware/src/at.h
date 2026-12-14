/* A7670C AT command engine: line reader, blocking commands with timeout, URC capture.
 * URCs (new SMS, MQTT receive, link lost, RING) only set flags / fill buffers here;
 * the main loop acts on them, so no AT command is ever issued from inside a URC. */
#ifndef AT_H
#define AT_H
#include <stdint.h>

enum { AT_OK = 0, AT_ERR = -1, AT_TIMEOUT = -2 };

typedef void (*at_line_fn)(const char *line);

void   at_poll(void);                                         /* read & dispatch received lines */
int8_t at_cmd(const char *cmd, uint32_t timeout_ms, at_line_fn cb);
/* sends cmd, waits for the '>' prompt, sends len bytes of data (+Ctrl-Z if ctrlz), waits OK */
int8_t at_cmd_data(const char *cmd, const char *data, uint16_t len, uint8_t ctrlz, uint32_t timeout_ms);
/* arm a wait BEFORE sending a command whose result URC may arrive early */
void   at_wait_arm(const char *prefix, char *out, uint8_t cap);
/* waits for a line starting with prefix (e.g. "+CMQTTCONNECT: 0,"); copies it to out */
int8_t at_wait(const char *prefix, uint32_t timeout_ms, char *out, uint8_t cap);
/* after the next response line (inside cb), capture the following raw line into buf */
void   at_capture_next(char *buf, uint16_t cap);

/* ---- URC results ---- */
#define SMSQ_N 6
extern uint8_t  g_smsq[SMSQ_N];     /* indexes from +CMTI */
extern uint8_t  g_smsq_n;
extern char     g_mq_topic[40];
extern char     g_mq_payload[161];
extern uint8_t  g_mq_rx;            /* 1 = a complete message is in g_mq_topic / g_mq_payload */
extern uint8_t  g_mq_rx_bad;        /* payload did not fit */
extern uint8_t  g_mq_lost;          /* +CMQTTCONNLOST / +CMQTTNONET seen */
extern uint8_t  g_ring;             /* incoming call -> hang up */
#endif
