#ifndef SIM_H
#define SIM_H
#include <stdint.h>

typedef struct { char topic[128]; char payload[300]; int retain; uint32_t t; } pub_t;
typedef struct { char to[24]; char text[200]; uint32_t t; } smsout_t;
typedef struct {
    int  unregistered, broker_down, no_sim;
    char own_number[20];
    char expect_user[40], expect_pass[40];
    char client_id[64], connect_cmd[300], sslcfg[600], cmgs_to[24], last_payload[300], unknown[200];
    char cert_name[64]; int cert_stored, cert_len;
    int  connects;
} sim_cfg_t;

extern sim_cfg_t S;
extern uint32_t sim_now;
extern uint8_t  sim_out[4], sim_led, sim_en, sim_key;
extern uint8_t  sim_flash[];
extern int      sim_flash_writes, sim_en_low_events;
extern pub_t    pubs[]; extern int npubs;
extern smsout_t smsout[]; extern int nsmsout;
extern char     cmdlog[][200]; extern int ncmd;

void sim_modem_on(void);
void sim_mqtt_in(const char *topic, const char *payload);
void sim_sms_in(const char *from, const char *text);
int  sim_sms_stored(void);
void sim_conn_lost(void);
void sim_ring(void);
int  sim_mq_connected(void);
const char *sim_will_topic(void);
const char *sim_will_msg(void);
const char *sim_sub_topic(void);
#endif
