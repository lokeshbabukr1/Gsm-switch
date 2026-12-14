#include "app.h"
#include "proto.h"
#include "store.h"
#include "hal.h"
#include "util.h"
#include "config.h"

int16_t g_rssi = 99;
uint8_t g_publish_needed;
uint8_t g_id_changed;

static uint8_t  sw;                    /* current outputs */
static uint8_t  dirty;                 /* g_rec differs from flash */
static uint32_t last_save_ms;
static uint8_t  saved_once;

/* lockout (ICD 7): times of the last LOCK_FAILS wrong PINs, MQTT and SMS together */
static uint32_t fail_t[LOCK_FAILS];
static uint8_t  fail_n, fail_i;
static uint32_t lock_until;            /* hal_sec(); 0 = not locked */

/* duplicate filter (ICD 6.2): last 8 rids and their result */
#define RID_N 8
static uint16_t rid_v[RID_N];
static uint8_t  rid_res[RID_N];        /* 0 = ok, else error index + 1 */
static uint8_t  rid_i;

/* SMS error-reply limiter (ICD 5.3): per sender, max SMS_ERR_REPLIES per hour */
#define SPAM_N 4
static struct { char num[11]; uint32_t t0; uint8_t n; } spam[SPAM_N];

static const char *const ERRS[] = { "PIN", "LOCK", "CH", "OP", "VER" };
enum { E_OK = 0, E_PIN, E_LOCK, E_CH, E_OP, E_VER };

/* ------------------------------------------------------------- outputs --- */

static void set_sw(uint8_t v)
{
    v &= (1u << CHANNELS) - 1;
    for (uint8_t i = 0; i < CHANNELS; i++) hal_out(i, (v >> i) & 1);
    if (v != sw) { sw = v; g_rec.sw = v; dirty = 1; }
}

uint8_t app_sw(void) { return sw; }

void app_init(void)
{
    store_load();
    for (uint8_t i = 0; i < CHANNELS; i++) hal_out(i, 0);
    sw = 0;
    if ((g_rec.flags & FLAG_RESTORE) && g_rec.sw) {
        /* restore one channel at a time so inrush currents do not add up */
        for (uint8_t i = 0; i < CHANNELS; i++) {
            if (!((g_rec.sw >> i) & 1)) continue;
            sw |= (uint8_t)(1u << i);
            hal_out(i, 1);
            hal_delay_ms(RESTORE_STAGGER_MS);
        }
    } else if (g_rec.sw) {
        g_rec.sw = 0; dirty = 1;      /* "all OFF after power failure" */
    }
    g_publish_needed = 1;
}

void app_poll(void)
{
    if (!dirty) return;
    uint32_t now = hal_ms();
    if (saved_once && now - last_save_ms < SAVE_MIN_MS) return;
    store_save();                     /* on failure the data stays dirty-free; the next change retries */
    dirty = 0; last_save_ms = now; saved_once = 1;
}

/* ------------------------------------------------------------ security --- */

static int locked(void)
{
    if (lock_until && hal_sec() < lock_until) return 1;
    lock_until = 0;
    return 0;
}

static void count_fail(void)
{
    uint32_t now = hal_sec();
    fail_t[fail_i] = now; fail_i = (uint8_t)((fail_i + 1) % LOCK_FAILS);
    if (fail_n < LOCK_FAILS) fail_n++;
    if (fail_n == LOCK_FAILS) {
        uint32_t oldest = fail_t[fail_i];             /* ring is full: fail_i is the oldest */
        if (now - oldest < LOCK_WINDOW_S) { lock_until = now + LOCK_TIME_S; fail_n = 0; }
    }
}

static int pin_ok(const char *p) { return p[0] && u_eq(p, g_rec.pin); }

/* ------------------------------------------------------------------ MQTT --- */

static void reply(char *out, uint16_t cap, int32_t rid, uint8_t e)
{
    json_state(out, cap, rid, e == E_OK, e ? ERRS[e - 1] : 0, sw, g_rssi, hal_sec());
}

void app_state_json(char *out, uint16_t cap) { reply(out, cap, -1, E_OK); }

void app_mqtt(const char *payload, uint8_t truncated, char *out, uint16_t cap)
{
    mcmd_t c;
    json_parse_cmd(payload, &c);
    if (truncated) { reply(out, cap, c.rid, E_OP); return; }   /* over 160 bytes: never acted on */

    if (c.v != PROTO_V) { reply(out, cap, c.rid, c.v == -1 ? E_OP : E_VER); return; }
    if (c.rid < 0) { reply(out, cap, -1, E_OP); return; }   /* cannot correlate: no rid in reply */

    for (uint8_t i = 0; i < RID_N; i++)                    /* QoS 1 repeat: answer, do not act */
        if (rid_v[i] == (uint16_t)c.rid) { reply(out, cap, c.rid, rid_res[i]); return; }

    uint8_t e = E_OK;
    if (locked()) e = E_LOCK;
    else if (!c.pin[0]) e = E_OP;
    else if (!pin_ok(c.pin)) { e = E_PIN; count_fail(); }
    else if (c.op == OP_GET) { /* state only */ }
    else if (c.op == OP_SET) {
        if (c.ch < 1 || c.ch > CHANNELS) e = E_CH;
        else if (c.on < 0) e = E_OP;
        else {
            uint8_t m = (uint8_t)(1u << (c.ch - 1));
            set_sw(c.on ? (uint8_t)(sw | m) : (uint8_t)(sw & ~m));
        }
    }
    else if (c.op == OP_ALL) {
        if (c.on < 0) e = E_OP;
        else set_sw(c.on ? 0x0F : 0);
    }
    else e = E_OP;

    rid_v[rid_i] = (uint16_t)c.rid; rid_res[rid_i] = e; rid_i = (uint8_t)((rid_i + 1) % RID_N);
    reply(out, cap, c.rid, e);
}

/* ------------------------------------------------------------------- SMS --- */

/* 1 = an error reply may be sent to this number (max SMS_ERR_REPLIES per hour) */
static int err_reply_allowed(const char *sender)
{
    char d[20]; uint8_t n = u_digits_only(d, sender, sizeof d);
    const char *last10 = n > 10 ? d + n - 10 : d;
    uint32_t now = hal_sec();
    uint8_t slot = 0; uint32_t oldest = 0xFFFFFFFF;
    for (uint8_t i = 0; i < SPAM_N; i++) {
        if (u_eq(spam[i].num, last10)) { slot = i; goto found; }
        if (spam[i].t0 < oldest) { oldest = spam[i].t0; slot = i; }
    }
    u_copy(spam[slot].num, last10, sizeof spam[slot].num);
    spam[slot].t0 = now; spam[slot].n = 0;
found:
    if (now - spam[slot].t0 >= 3600) { spam[slot].t0 = now; spam[slot].n = 0; }
    return ++spam[slot].n <= SMS_ERR_REPLIES;
}

int app_sms(const char *sender, const char *text, char *out, uint16_t cap)
{
    scmd_t c;
    out[0] = 0;
    if (!sender_is_person(sender)) return 0;        /* operator / short code / alpha sender */
    sms_parse(text, &c);
    if (c.cmd == S_IGNORE) return 0;

    uint8_t owner = g_rec.owner[0] && u_same_phone(sender, g_rec.owner);
    sbuf b; sb_init(&b, out, cap);

    if (!owner && locked()) {
        if (!err_reply_allowed(sender)) return 0;
        sb_s(&b, "ERR LOCK"); return 1;
    }
    if (!pin_ok(c.pin)) {
        if (!owner) count_fail();
        if (!err_reply_allowed(sender)) return 0;
        sb_s(&b, "ERR PIN"); return 1;
    }

    uint8_t before = sw;
    switch (c.cmd) {
    case S_ON:      set_sw((uint8_t)(sw | (1u << (c.ch - 1)))); break;
    case S_OFF:     set_sw((uint8_t)(sw & ~(1u << (c.ch - 1)))); break;
    case S_ALLON:   set_sw(0x0F); break;
    case S_ALLOFF:  set_sw(0); break;
    case S_STATUS:  break;
    case S_NEWPIN:  u_copy(g_rec.pin, c.arg, sizeof g_rec.pin); dirty = 1; sb_s(&b, "PIN OK"); return 1;
    case S_OWNER:   u_digits_only(g_rec.owner, sender, sizeof g_rec.owner); dirty = 1; sb_s(&b, "OWNER OK"); return 1;
    case S_ID:      u_copy(g_rec.id, c.arg, sizeof g_rec.id); dirty = 1; g_id_changed = 1;
                    sb_s(&b, "ID OK "); sb_s(&b, g_rec.id); return 1;
    case S_RESTORE: g_rec.flags = (uint8_t)(c.flag ? (g_rec.flags | FLAG_RESTORE) : (g_rec.flags & ~FLAG_RESTORE));
                    dirty = 1; sb_s(&b, c.flag ? "RESTORE ON" : "RESTORE OFF"); return 1;
    case S_BADCH:   sb_s(&b, "ERR CH"); return 1;
    default:        sb_s(&b, "ERR CMD"); return 1;
    }
    if (sw != before) g_publish_needed = 1;          /* ICD 5.3: keep app screens in sync */
    sms_state(out, cap, sw, g_rssi);
    return 1;
}
