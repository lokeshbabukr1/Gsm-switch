/* PC simulation of the Rev D.6 board: HAL (time, GPIO, flash, UART) + a fake SIMCom A7670C
 * that answers the AT commands the firmware uses, an MQTT broker view and an SMS network. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "sim.h"
#include "../src/hal.h"

/* ------------------------------------------------------------------ HAL --- */
uint32_t sim_now;                       /* virtual ms */
uint8_t  sim_out[4];
uint8_t  sim_led, sim_en = 1, sim_key;
uint8_t  sim_flash[STORE_PAGES * 64];
int      sim_flash_writes;
int      sim_en_low_events;

void hal_init(void) {}
uint32_t hal_ms(void) { return ++sim_now; }          /* every poll costs 1 ms of virtual time */
uint32_t hal_sec(void) { return sim_now / 1000; }
void hal_wdt_feed(void) {}
void hal_reset(void) { fprintf(stderr, "hal_reset\n"); exit(3); }
void hal_delay_ms(uint32_t ms) { sim_now += ms; }
void hal_out(uint8_t ch, uint8_t on) { if (ch < 4) sim_out[ch] = on; }
void hal_led(uint8_t on) { sim_led = on; }
const uint8_t *hal_store_page(uint8_t i) { return sim_flash + 64 * i; }
int hal_store_write(uint8_t i, const uint8_t *d) { memcpy(sim_flash + 64 * i, d, 64); sim_flash_writes++; return 0; }

/* -------------------------------------------------------- fake A7670C --- */
static char rxq[65536]; static int rx_h, rx_t;       /* modem -> MCU */
static char cmdl[512]; static int cl;                /* MCU -> modem line */
static int  data_need; static char data[4096]; static int dl; static int data_kind;
static char mq_topic[128], will_topic[128], will_msg[128], sub_topic[128];
static int  powered = 1, booted, mq_started, mq_connected;

sim_cfg_t   S;                                         /* test-controlled behaviour */
pub_t       pubs[512];   int npubs;
smsout_t    smsout[256]; int nsmsout;
char        cmdlog[4000][200]; int ncmd;
static struct { int used; char from[24]; char text[200]; } sim_sms[30];

static void emit(const char *fmt, ...)
{
    char b[600]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    for (char *p = b; *p; p++) { rxq[rx_h] = *p; rx_h = (rx_h + 1) % (int)sizeof rxq; }
}
#define LINE(...) do { emit("\r\n"); emit(__VA_ARGS__); emit("\r\n"); } while (0)
#define OK() LINE("OK")

int hal_uart_getc(void)
{
    if (rx_t == rx_h) return -1;
    int c = (unsigned char)rxq[rx_t]; rx_t = (rx_t + 1) % (int)sizeof rxq; return c;
}

void hal_modem_power(uint8_t on)
{
    if (!on && sim_en) { sim_en_low_events++; }
    sim_en = on;
    if (!on) { powered = 0; booted = 0; mq_started = 0; mq_connected = 0; rx_h = rx_t = 0; }
    else powered = 1;
}
void hal_pwrkey(uint8_t p)
{
    if (sim_key && !p && powered && !booted) {        /* key released after a press: boot */
        booted = 1;
        LINE("*ATREADY: 1"); LINE("+CPIN: READY"); LINE("SMS DONE"); LINE("PB DONE");
    }
    sim_key = p;
}

void sim_modem_on(void) { booted = 1; }              /* modem already running at MCU start */

static const char *q(const char *s, int n, char *out)   /* n-th quoted string */
{
    int k = 0; out[0] = 0;
    for (const char *p = s; *p; p++) if (*p == '"') {
        const char *e = strchr(p + 1, '"'); if (!e) break;
        if (k++ == n) { memcpy(out, p + 1, e - p - 1); out[e - p - 1] = 0; return out; }
        p = e;
    }
    return out;
}

static void start_data(int n, int kind) { data_need = n; dl = 0; data_kind = kind; emit("\r\n> "); }

static void data_done(void)
{
    data[dl] = 0;
    switch (data_kind) {
    case 1: strcpy(mq_topic, data); OK(); break;
    case 2: strcpy(S.last_payload, data); OK(); break;
    case 3: strcpy(will_topic, data); OK(); break;
    case 4: strcpy(will_msg, data); OK(); break;
    case 5: strcpy(sub_topic, data); OK();
            if (mq_connected) LINE("+CMQTTSUB: 0,0"); else LINE("+CMQTTSUB: 0,11"); break;
    case 6: S.cert_stored = 1; S.cert_len = dl; OK(); break;
    case 7: { /* SMS text terminated by Ctrl-Z */
        smsout_t *m = &smsout[nsmsout++]; strcpy(m->to, S.cmgs_to); strcpy(m->text, data); m->t = sim_now;
        LINE("+CMGS: %d", nsmsout); OK(); break; }
    }
    data_need = 0; data_kind = 0;
}

static void command(const char *c)
{
    char a[256], b[256];
    if (ncmd < 4000) snprintf(cmdlog[ncmd++], 200, "%s", c);
    if (!powered || !booted) return;
    if (!strcmp(c, "AT") || !strcmp(c, "ATE0") || !strcmp(c, "ATH")) { OK(); return; }
    if (!strcmp(c, "AT+CPIN?")) { if (S.no_sim) LINE("+CME ERROR: 10"); else { LINE("+CPIN: READY"); OK(); } return; }
    if (!strncmp(c, "AT+CNMP=", 8) || !strncmp(c, "AT+CMGF=", 8) || !strncmp(c, "AT+CSCS=", 8) ||
        !strncmp(c, "AT+CNMI=", 8) || !strncmp(c, "AT+CGDCONT", 10) || !strncmp(c, "AT+CSSLCFG=", 11)) {
        if (!strncmp(c, "AT+CSSLCFG=", 11) && strlen(S.sslcfg) + strlen(c) < sizeof S.sslcfg - 2) { strcat(S.sslcfg, c + 11); strcat(S.sslcfg, ";"); }
        OK(); return;
    }
    if (!strncmp(c, "AT+CPMS=", 8)) { LINE("+CPMS: 0,30,0,30,0,30"); OK(); return; }
    if (!strcmp(c, "AT+CNUM")) { if (S.own_number[0]) LINE("+CNUM: \"\",\"+%s\",145", S.own_number); OK(); return; }
    if (!strcmp(c, "AT+CEREG?")) { LINE("+CEREG: 0,%d", S.unregistered ? 2 : 1); OK(); return; }
    if (!strcmp(c, "AT+CSQ")) { LINE("+CSQ: 21,99"); OK(); return; }
    if (!strncmp(c, "AT+CMGD=", 8)) {
        int i = atoi(c + 8); const char *f = strchr(c, ',');
        if (f && atoi(f + 1) == 4) memset(sim_sms, 0, sizeof sim_sms);
        else if (i >= 0 && i < 30) sim_sms[i].used = 0;
        OK(); return;
    }
    if (!strncmp(c, "AT+CMGR=", 8)) {
        int i = atoi(c + 8);
        if (i >= 0 && i < 30 && sim_sms[i].used) {
            LINE("+CMGR: \"REC UNREAD\",\"%s\",\"\",\"26/12/14,15:00:00+22\"", sim_sms[i].from);
            emit("%s\r\n", sim_sms[i].text);
        }
        OK(); return;
    }
    if (!strncmp(c, "AT+CMGS=", 8)) { q(c, 0, S.cmgs_to); start_data(-1, 7); return; }
    if (!strcmp(c, "AT+CCERTLIST")) { if (S.cert_stored) LINE("+CCERTLIST: \"%s\"", S.cert_name); OK(); return; }
    if (!strncmp(c, "AT+CCERTDOWN=", 13)) { q(c, 0, S.cert_name); start_data(atoi(strrchr(c, ',') + 1), 6); return; }
    if (!strcmp(c, "AT+CMQTTSTART")) { OK(); LINE("+CMQTTSTART: %d", mq_started ? 23 : 0); mq_started = 1; return; }
    if (!strcmp(c, "AT+CMQTTSTOP")) { if (mq_started) { mq_started = 0; LINE("+CMQTTSTOP: 0"); OK(); } else LINE("ERROR"); return; }
    if (!strncmp(c, "AT+CMQTTREL=", 12)) { OK(); return; }
    if (!strncmp(c, "AT+CMQTTDISC=", 13)) { if (mq_connected) { mq_connected = 0; OK(); LINE("+CMQTTDISC: 0,0"); } else LINE("ERROR"); return; }
    if (!strncmp(c, "AT+CMQTTACCQ=", 13)) { q(c, 0, S.client_id); OK(); return; }
    if (!strncmp(c, "AT+CMQTTSSLCFG=", 15)) { OK(); return; }
    if (!strncmp(c, "AT+CMQTTWILLTOPIC=0,", 20)) { start_data(atoi(c + 20), 3); return; }
    if (!strncmp(c, "AT+CMQTTWILLMSG=0,", 18)) { start_data(atoi(c + 18), 4); return; }
    if (!strncmp(c, "AT+CMQTTTOPIC=0,", 16)) { start_data(atoi(c + 16), 1); return; }
    if (!strncmp(c, "AT+CMQTTPAYLOAD=0,", 18)) { start_data(atoi(c + 18), 2); return; }
    if (!strncmp(c, "AT+CMQTTSUB=0,", 14)) { start_data(atoi(c + 14), 5); return; }
    if (!strncmp(c, "AT+CMQTTCONNECT=0,", 18)) {
        strcpy(S.connect_cmd, c); OK();
        S.connects++;
        if (!S.unregistered && !S.broker_down && !strcmp(q(c, 1, a), S.expect_user) && !strcmp(q(c, 2, b), S.expect_pass)) {
            mq_connected = 1; LINE("+CMQTTCONNECT: 0,0");
        } else LINE("+CMQTTCONNECT: 0,%d", S.broker_down ? 6 : 5);
        return;
    }
    if (!strncmp(c, "AT+CMQTTPUB=0,", 14)) {
        OK();
        if (!mq_connected) { LINE("+CMQTTPUB: 0,11"); return; }
        pub_t *p = &pubs[npubs++ % 512];
        strcpy(p->topic, mq_topic); strcpy(p->payload, S.last_payload);
        p->retain = atoi(strrchr(c, ',') + 1); p->t = sim_now;
        LINE("+CMQTTPUB: 0,0");
        return;
    }
    LINE("ERROR");
    snprintf(S.unknown, sizeof S.unknown, "%s", c);
}

void hal_uart_write(const char *s, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++) {
        char ch = s[i];
        if (data_kind) {
            if (data_kind == 7) { if (ch == 0x1A) { data_done(); } else data[dl++] = ch; continue; }
            data[dl++] = ch;
            if (dl == data_need) data_done();
            continue;
        }
        if (ch == '\r') { cmdl[cl] = 0; if (cl) command(cmdl); cl = 0; continue; }
        if (ch != '\n' && cl < (int)sizeof cmdl - 1) cmdl[cl++] = ch;
    }
}

/* --------------------------------------------------------- injections --- */
void sim_mqtt_in(const char *topic, const char *payload)
{
    if (!mq_connected || strcmp(topic, sub_topic)) return;   /* broker delivers only subscribed */
    LINE("+CMQTTRXSTART: 0,%d,%d", (int)strlen(topic), (int)strlen(payload));
    LINE("+CMQTTRXTOPIC: 0,%d", (int)strlen(topic)); emit("%s\r\n", topic);
    LINE("+CMQTTRXPAYLOAD: 0,%d", (int)strlen(payload)); emit("%s\r\n", payload);
    LINE("+CMQTTRXEND: 0");
}
void sim_sms_in(const char *from, const char *text)
{
    for (int i = 1; i < 30; i++) if (!sim_sms[i].used) {
        sim_sms[i].used = 1; strcpy(sim_sms[i].from, from); strcpy(sim_sms[i].text, text);
        if (booted) LINE("+CMTI: \"SM\",%d", i);
        return;
    }
}
int  sim_sms_stored(void) { int n = 0; for (int i = 0; i < 30; i++) n += sim_sms[i].used; return n; }
void sim_conn_lost(void) { if (mq_connected) { mq_connected = 0; LINE("+CMQTTCONNLOST: 0,1"); } }
void sim_ring(void) { LINE("RING"); }
int  sim_mq_connected(void) { return mq_connected; }
const char *sim_will_topic(void) { return will_topic; }
const char *sim_will_msg(void) { return will_msg; }
const char *sim_sub_topic(void) { return sub_topic; }
