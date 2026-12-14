#include "modem.h"
#include "at.h"
#include "app.h"
#include "store.h"
#include "proto.h"
#include "hal.h"
#include "util.h"
#include "config.h"

enum { ST_POWERUP = 0, ST_INIT, ST_NETWAIT, ST_READY, ST_CYCLE };

static uint8_t  st = ST_POWERUP;
static uint8_t  mq_up;
static uint8_t  backoff;              /* index into BACKOFF_S */
static uint32_t next_try_ms, net_t0, last_csq_ms, last_pub_ms, unreg_since;
static uint8_t  unreg, at_fails;
static uint32_t last_reg_ms;

static const uint8_t BACKOFF_S[] = { 5, 10, 20, 60 };   /* ICD 6.1 reconnect */

static char cmd[160];                 /* AT command being built */
static char out[160];                 /* JSON / SMS reply being built */
static char tmp[48];                  /* URC capture */
static char sms_from[20];
static char sms_text[161];

uint8_t modem_mqtt_up(void) { return mq_up; }
uint8_t modem_led(void) { return st != ST_READY ? LED_NONET : mq_up ? LED_ONLINE : LED_SMSONLY; }

/* ------------------------------------------------------------ helpers --- */

static int ok(int8_t rc)
{
    if (rc == AT_TIMEOUT) { if (++at_fails >= 3) st = ST_CYCLE; }   /* modem stopped answering */
    else at_fails = 0;
    return rc == AT_OK;
}

static int32_t field(const char *s, uint8_t n)      /* n-th number after ':' (0-based) */
{
    while (*s && *s != ':') s++;
    if (*s) s++;
    while (*s == ' ') s++;
    while (n--) { while (*s && *s != ',') s++; if (*s) s++; }
    uint8_t okd; int32_t v = u_atoi(s, 0, &okd);
    return okd ? v : -1;
}

static void topic(char *dst, uint8_t cap, const char *leaf)
{
    sbuf b; sb_init(&b, dst, cap);
    sb_s(&b, TOPIC_ROOT "/"); sb_s(&b, g_rec.id); sb_c(&b, '/'); sb_s(&b, leaf);
}

/* ------------------------------------------------------- power / init --- */

static int probe(uint8_t tries)
{
    while (tries--) {
        if (at_cmd("AT", 300, 0) == AT_OK) return 1;
        hal_delay_ms(200);
    }
    return 0;
}

static int power_on(void)
{
    hal_modem_power(1);
    hal_delay_ms(500);
    for (uint8_t k = 0; k < 2; k++) {
        if (probe(3)) return 1;                 /* already running (e.g. after an MCU reset) */
        hal_pwrkey(1); hal_delay_ms(500); hal_pwrkey(0);   /* >= 50 ms press = power on */
        uint32_t t0 = hal_ms();
        while (hal_ms() - t0 < 20000) if (probe(1)) return 1;
    }
    return 0;
}

static uint8_t cpin_ready;
static void cpin_cb(const char *l) { if (u_starts(l, "+CPIN: READY")) cpin_ready = 1; }

static void cnum_cb(const char *l)              /* +CNUM: "","+919876543210",145 */
{
    if (!u_starts(l, "+CNUM:")) return;
    const char *q = l; uint8_t quotes = 0;
    while (*q && quotes < 3) if (*q++ == '"') quotes++;
    if (quotes < 3) return;
    char num[20]; uint8_t n = 0;
    while (*q && *q != '"' && n < sizeof num - 1) num[n++] = *q++;
    num[n] = 0;
    if (sender_is_person(num)) { u_digits_only(g_rec.id, num, sizeof g_rec.id); store_save(); }
}

static int modem_init(void)
{
    ok(at_cmd("ATE0", 1000, 0));
    cpin_ready = 0;
    for (uint8_t i = 0; i < 10 && !cpin_ready; i++) {
        at_cmd("AT+CPIN?", 2000, cpin_cb);
        if (!cpin_ready) hal_delay_ms(1000);
    }
    if (!cpin_ready) return 0;                                   /* no SIM / SIM PIN set */
    at_cmd("AT+CNMP=38", 5000, 0);                               /* LTE only: 5 V supply cannot do GSM bursts */
    if (APN[0]) {
        sbuf b; sb_init(&b, cmd, sizeof cmd);
        sb_s(&b, "AT+CGDCONT=1,\"IP\",\""); sb_s(&b, APN); sb_c(&b, '"');
        at_cmd(cmd, 2000, 0);
    }
    if (!ok(at_cmd("AT+CMGF=1", 2000, 0))) return 0;            /* SMS text mode */
    at_cmd("AT+CSCS=\"GSM\"", 2000, 0);
    at_cmd("AT+CPMS=\"SM\",\"SM\",\"SM\"", 5000, 0);
    at_cmd("AT+CNMI=2,1,0,0,0", 2000, 0);                        /* new SMS -> +CMTI */
    at_cmd("AT+CMGD=1,4", 10000, 0);  /* drop SMS that arrived while off: no stale commands */
    g_smsq_n = 0;
    if (!g_rec.id[0]) at_cmd("AT+CNUM", 3000, cnum_cb);
    return 1;
}

static int8_t reg_state;
static void creg_cb(const char *l) { if (u_starts(l, "+CEREG:") || u_starts(l, "+CREG:")) reg_state = (int8_t)field(l, 1); }

static int registered(void)
{
    reg_state = -1;
    at_cmd("AT+CEREG?", 2000, creg_cb);
    return reg_state == 1 || reg_state == 5;
}

static void csq_cb(const char *l)
{
    if (!u_starts(l, "+CSQ:")) return;
    int32_t v = field(l, 0);
    g_rssi = (v < 0 || v == 99) ? 99 : (int16_t)(-113 + 2 * v);
}

/* ---------------------------------------------------------------- MQTT --- */

#ifdef CA_PEM
static uint8_t cert_found;
static void certlist_cb(const char *l) { if (u_starts(l, "+CCERTLIST:") && u_has(l, CA_NAME)) cert_found = 1; }
#endif

static int mq_data(const char *head, const char *data)
{
    uint16_t n = u_len(data);
    sbuf b; sb_init(&b, cmd, sizeof cmd); sb_s(&b, head); sb_u(&b, n);
    return ok(at_cmd_data(cmd, data, n, 0, 5000));
}

static int mq_publish(const char *payload)
{
    topic(tmp, sizeof tmp, "state");
    if (!mq_data("AT+CMQTTTOPIC=0,", tmp)) return 0;
    if (!mq_data("AT+CMQTTPAYLOAD=0,", payload)) return 0;
    at_wait_arm("+CMQTTPUB: 0,", tmp, sizeof tmp);
    if (!ok(at_cmd("AT+CMQTTPUB=0,1,60,1", 5000, 0))) return 0;   /* QoS 1, retained */
    if (at_wait("+CMQTTPUB: 0,", 15000, tmp, sizeof tmp) != AT_OK) return 0;
    if (field(tmp, 1) != 0) return 0;
    last_pub_ms = hal_ms();
    return 1;
}

static void mq_down(void)
{
    mq_up = 0;
    next_try_ms = hal_ms() + (uint32_t)BACKOFF_S[backoff] * 1000u;
    if (backoff < sizeof BACKOFF_S - 1) backoff++;
}

static void mq_cleanup(void)
{
    at_cmd("AT+CMQTTDISC=0,60", 5000, 0);
    at_cmd("AT+CMQTTREL=0", 2000, 0);
    at_cmd("AT+CMQTTSTOP", 5000, 0);
}

static int mq_connect(void)
{
    sbuf b;
    mq_cleanup();                                        /* the modem may still hold an old session */

    at_cmd("AT+CSSLCFG=\"sslversion\",0,4", 2000, 0);   /* TLS 1.2 */
    at_cmd("AT+CSSLCFG=\"enableSNI\",0,1", 2000, 0);    /* EMQX Serverless needs SNI */
    at_cmd("AT+CSSLCFG=\"ignorelocaltime\",0,1", 2000, 0); /* no RTC: do not fail on cert dates */
#ifdef CA_PEM
    cert_found = 0;
    at_cmd("AT+CCERTLIST", 3000, certlist_cb);
    if (!cert_found) {
        sb_init(&b, cmd, sizeof cmd);
        sb_s(&b, "AT+CCERTDOWN=\"" CA_NAME "\","); sb_u(&b, sizeof(CA_PEM) - 1);
        if (!ok(at_cmd_data(cmd, CA_PEM, sizeof(CA_PEM) - 1, 0, 10000))) return 0;
    }
    at_cmd("AT+CSSLCFG=\"authmode\",0,1", 2000, 0);    /* verify the server */
    at_cmd("AT+CSSLCFG=\"cacert\",0,\"" CA_NAME "\"", 2000, 0);
#else
    at_cmd("AT+CSSLCFG=\"authmode\",0,0", 2000, 0);    /* prototype: encrypted, server not verified */
#endif

    at_wait_arm("+CMQTTSTART:", tmp, sizeof tmp);
    if (!ok(at_cmd("AT+CMQTTSTART", 5000, 0))) return 0;
    if (at_wait("+CMQTTSTART:", 5000, tmp, sizeof tmp) != AT_OK || field(tmp, 0) != 0) return 0;

    sb_init(&b, cmd, sizeof cmd);
    sb_s(&b, "AT+CMQTTACCQ=0,\"dev_"); sb_s(&b, g_rec.id); sb_s(&b, "\",1");   /* 1 = TLS */
    if (!ok(at_cmd(cmd, 3000, 0))) return 0;
    if (!ok(at_cmd("AT+CMQTTSSLCFG=0,0", 2000, 0))) return 0;

    /* Last Will: the A7670C cannot retain it; the app's first "get" detects a dead board */
    topic(tmp, sizeof tmp, "state");
    if (!mq_data("AT+CMQTTWILLTOPIC=0,", tmp)) return 0;
    sb_init(&b, cmd, sizeof cmd); sb_s(&b, "AT+CMQTTWILLMSG=0,");
    sb_u(&b, sizeof("{\"v\":1,\"online\":false}") - 1); sb_s(&b, ",1");
    if (!ok(at_cmd_data(cmd, "{\"v\":1,\"online\":false}", sizeof("{\"v\":1,\"online\":false}") - 1, 0, 5000))) return 0;

    sb_init(&b, cmd, sizeof cmd);
    sb_s(&b, "AT+CMQTTCONNECT=0,\"tcp://" BROKER_HOST ":"); sb_u(&b, BROKER_PORT);
    sb_s(&b, "\","); sb_u(&b, MQTT_KEEPALIVE_S);
    sb_s(&b, ",1,\"" BOARD_USER "\",\"" BOARD_PASS "\"");
    if (b.ovf) return 0;
    at_wait_arm("+CMQTTCONNECT: 0,", tmp, sizeof tmp);
    if (!ok(at_cmd(cmd, 5000, 0))) return 0;
    if (at_wait("+CMQTTCONNECT: 0,", 30000, tmp, sizeof tmp) != AT_OK || field(tmp, 1) != 0) return 0;

    topic(tmp, sizeof tmp, "cmd");
    sb_init(&b, cmd, sizeof cmd); sb_s(&b, "AT+CMQTTSUB=0,"); sb_u(&b, u_len(tmp)); sb_s(&b, ",1");
    char t2[40]; u_copy(t2, tmp, sizeof t2);
    at_wait_arm("+CMQTTSUB: 0,", tmp, sizeof tmp);
    if (!ok(at_cmd_data(cmd, t2, u_len(t2), 0, 5000))) return 0;
    if (at_wait("+CMQTTSUB: 0,", 10000, tmp, sizeof tmp) != AT_OK || field(tmp, 1) != 0) return 0;

    mq_up = 1; backoff = 0; g_mq_lost = 0;
    app_state_json(out, sizeof out);                       /* ICD 3.3: state right after connect */
    if (!mq_publish(out)) { mq_up = 0; return 0; }
    g_publish_needed = 0;
    return 1;
}

static void handle_mqtt_rx(void)
{
    g_mq_rx = 0;
    char want[40]; topic(want, sizeof want, "cmd");
    if (!u_eq(g_mq_topic, want)) return;
    app_mqtt(g_mq_payload, g_mq_rx_bad, out, sizeof out);
    if (!mq_publish(out)) mq_down();
}

/* ----------------------------------------------------------------- SMS --- */

static void cmgr_cb(const char *l)      /* +CMGR: "REC UNREAD","+919876543210","","26/12/14,..." */
{
    if (!u_starts(l, "+CMGR:")) return;
    const char *q = l; uint8_t quotes = 0;
    while (*q && quotes < 3) if (*q++ == '"') quotes++;
    uint8_t n = 0;
    while (*q && *q != '"' && n < sizeof sms_from - 1) sms_from[n++] = *q++;
    sms_from[n] = 0;
    at_capture_next(sms_text, sizeof sms_text);
}

static void handle_sms(void)
{
    uint8_t idx = g_smsq[0];
    for (uint8_t i = 1; i < g_smsq_n; i++) g_smsq[i - 1] = g_smsq[i];
    g_smsq_n--;

    sms_from[0] = 0; sms_text[0] = 0;
    sbuf b; sb_init(&b, cmd, sizeof cmd); sb_s(&b, "AT+CMGR="); sb_u(&b, idx);
    int8_t rc = at_cmd(cmd, 5000, cmgr_cb);
    sb_init(&b, cmd, sizeof cmd); sb_s(&b, "AT+CMGD="); sb_u(&b, idx);
    at_cmd(cmd, 5000, 0);                                   /* ICD 5.3: never let the SIM fill up */
    if (rc != AT_OK || !sms_from[0]) return;

    if (!app_sms(sms_from, sms_text, out, sizeof out)) return;
    sb_init(&b, cmd, sizeof cmd); sb_s(&b, "AT+CMGS=\""); sb_s(&b, sms_from); sb_c(&b, '"');
    ok(at_cmd_data(cmd, out, u_len(out), 1, 60000));
}

/* ---------------------------------------------------------- main step --- */

void modem_task(void)
{
    uint32_t now = hal_ms();
    switch (st) {
    case ST_POWERUP:
        mq_up = 0;
        st = power_on() ? ST_INIT : ST_CYCLE;
        break;

    case ST_INIT:
        if (modem_init()) { st = ST_NETWAIT; net_t0 = hal_ms(); }
        else st = ST_CYCLE;
        break;

    case ST_NETWAIT:
        if (now - last_reg_ms < 2000) break;               /* poll every 2 s, keep the loop running */
        last_reg_ms = now;
        if (registered()) {
            st = ST_READY; unreg = 0; backoff = 0; next_try_ms = hal_ms();
            last_csq_ms = hal_ms() - CSQ_PERIOD_MS;        /* read signal now */
        } else if (hal_ms() - net_t0 > NET_WATCHDOG_MS) st = ST_CYCLE;
        break;

    case ST_READY:
        if (g_ring) { g_ring = 0; at_cmd("ATH", 5000, 0); }          /* calls are not used */
        if (g_smsq_n) { handle_sms(); break; }
        if (g_mq_rx) { if (mq_up) handle_mqtt_rx(); else g_mq_rx = 0; break; }
        if (g_mq_lost) { g_mq_lost = 0; if (mq_up) mq_down(); }
        if (g_id_changed) { g_id_changed = 0; if (mq_up) { mq_cleanup(); mq_up = 0; } next_try_ms = now; }

        if (now - last_csq_ms >= CSQ_PERIOD_MS) {
            last_csq_ms = now;
            at_cmd("AT+CSQ", 2000, csq_cb);
            if (registered()) unreg = 0;
            else if (!unreg) { unreg = 1; unreg_since = now; }
            else if (now - unreg_since > NET_WATCHDOG_MS) { st = ST_CYCLE; break; }   /* ICD 6.1 */
        }

        if (!mq_up) {
            if (g_rec.id[0] && !unreg && (int32_t)(now - next_try_ms) >= 0) {
                if (!mq_connect()) { if (st == ST_READY) mq_down(); }
            }
        } else if (g_publish_needed || now - last_pub_ms >= HEARTBEAT_MS) {
            g_publish_needed = 0;
            app_state_json(out, sizeof out);
            if (!mq_publish(out)) mq_down();
        }
        break;

    case ST_CYCLE:                                    /* hard power cut through U2 EN (PA1) */
    default:
        mq_up = 0; at_fails = 0;
        hal_modem_power(0);
        hal_delay_ms(MODEM_OFF_MS);
        st = ST_POWERUP;
        break;
    }
}
