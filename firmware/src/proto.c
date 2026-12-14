#include "proto.h"
#include "util.h"
#include "config.h"

/* ------------------------------------------------------------------ JSON --- */

static const char *skip_ws(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; return p; }

/* Returns a pointer to the value of "key", or 0. The key must be followed by ':' so a
 * string VALUE equal to the key name is not mistaken for the key. */
static const char *jfind(const char *s, const char *key)
{
    uint16_t kl = u_len(key);
    for (const char *p = s; *p; p++) {
        if (*p != '"') continue;
        const char *q = p + 1; uint16_t i = 0;
        while (i < kl && q[i] == key[i]) i++;
        if (i != kl || q[kl] != '"') continue;
        const char *r = skip_ws(q + kl + 1);
        if (*r != ':') continue;
        return skip_ws(r + 1);
    }
    return 0;
}

static int32_t jint(const char *s, const char *key)
{
    const char *v = jfind(s, key); uint8_t ok; const char *e;
    if (!v) return -1;
    int32_t n = u_atoi(v, &e, &ok);
    if (!ok || *e == '.' || *e == 'e' || *e == 'E') return -2;   /* not an integer */
    return n;
}

/* copies a JSON string value; returns 0 if the key is missing or not a string */
static int jstr(const char *s, const char *key, char *out, uint8_t cap)
{
    const char *v = jfind(s, key);
    out[0] = 0;
    if (!v || *v != '"') return 0;
    v++;
    uint8_t n = 0;
    while (*v && *v != '"') {
        if (n + 1 >= cap) { out[0] = 0; return 0; }   /* too long: treat as invalid */
        out[n++] = *v++;
    }
    out[n] = 0;
    return *v == '"';
}

void json_parse_cmd(const char *s, mcmd_t *c)
{
    char op[8];
    c->v = jint(s, "v");
    c->rid = jint(s, "rid");
    if (c->rid < 1 || c->rid > 65535) c->rid = -1;
    if (!jstr(s, "pin", c->pin, sizeof c->pin)) c->pin[0] = 0;
    c->op = OP_NONE;
    if (jfind(s, "op")) {
        c->op = OP_BAD;
        if (jstr(s, "op", op, sizeof op)) {
            if (u_eq(op, "set")) c->op = OP_SET;
            else if (u_eq(op, "all")) c->op = OP_ALL;
            else if (u_eq(op, "get")) c->op = OP_GET;
        }
    }
    c->ch = jint(s, "ch");
    if (c->ch == -2) c->ch = 0;            /* present but not an integer -> invalid channel */
    if (c->ch == -1 && jfind(s, "ch")) c->ch = 0;
    c->on = -1;
    const char *v = jfind(s, "on");
    if (v) {
        if (u_starts(v, "true")) c->on = 1;
        else if (u_starts(v, "false")) c->on = 0;
    }
}

void json_state(char *out, uint16_t cap, int32_t rid, uint8_t ok, const char *err,
                uint8_t sw, int16_t rssi, uint32_t up)
{
    sbuf b; sb_init(&b, out, cap);
    sb_s(&b, "{\"v\":1");
    if (rid > 0) {
        sb_s(&b, ",\"rid\":"); sb_i(&b, rid);
        sb_s(&b, ok ? ",\"ok\":true" : ",\"ok\":false");
        if (!ok && err) { sb_s(&b, ",\"err\":\""); sb_s(&b, err); sb_c(&b, '"'); }
    }
    sb_s(&b, ",\"online\":true,\"sw\":[");
    for (uint8_t i = 0; i < CHANNELS; i++) { if (i) sb_c(&b, ','); sb_c(&b, (sw >> i) & 1 ? '1' : '0'); }
    sb_s(&b, "],\"rssi\":"); sb_i(&b, rssi);
    sb_s(&b, ",\"up\":"); sb_u(&b, up);
    sb_s(&b, ",\"fw\":\"" FW_VERSION "\"}");
}

/* ------------------------------------------------------------------- SMS --- */

int pin_valid(const char *p)
{
    uint8_t n = 0;
    while (p[n]) { if (!u_digit(p[n])) return 0; n++; }
    return n >= 4 && n <= 6;
}

int sender_is_person(const char *s)
{
    uint8_t d = 0;
    if (*s == '+') s++;
    for (; *s; s++) { if (!u_digit(*s)) return 0; d++; }
    return d >= 10;
}

/* splits into up to 4 upper-case tokens; returns the count */
static uint8_t tokens(const char *t, char tok[4][17])
{
    uint8_t n = 0;
    while (*t && n < 4) {
        while (*t == ' ' || *t == '\t' || *t == '\r' || *t == '\n') t++;
        if (!*t) break;
        uint8_t k = 0;
        while (*t && *t != ' ' && *t != '\t' && *t != '\r' && *t != '\n') {
            if (k < 16) tok[n][k++] = u_up(*t);
            t++;
        }
        tok[n][k] = 0;
        n++;
    }
    return n;
}

static int8_t chan(const char *s)
{
    if (s[0] >= '1' && s[0] <= '0' + CHANNELS && s[1] == 0) return (int8_t)(s[0] - '0');
    return -1;
}

void sms_parse(const char *text, scmd_t *c)
{
    char tok[4][17];
    memset(c, 0, sizeof *c);
    uint8_t n = tokens(text, tok);
    /* Anything that does not start with a 4-6 digit PIN is not a command: ignored silently
     * (no reply, no lockout count) so stray texts and adverts cannot lock the board. */
    if (n == 0 || !pin_valid(tok[0])) { c->cmd = S_IGNORE; return; }
    u_copy(c->pin, tok[0], sizeof c->pin);
    c->cmd = S_BADCMD;
    if (n < 2) return;
    const char *w = tok[1];
    if (u_eq(w, "ON") || u_eq(w, "OFF")) {
        if (n >= 3 && chan(tok[2]) > 0) { c->ch = chan(tok[2]); c->cmd = u_eq(w, "ON") ? S_ON : S_OFF; }
        else c->cmd = S_BADCH;
    } else if (u_eq(w, "ALL")) {
        if (n >= 3 && u_eq(tok[2], "ON")) c->cmd = S_ALLON;
        else if (n >= 3 && u_eq(tok[2], "OFF")) c->cmd = S_ALLOFF;
    } else if (u_eq(w, "STATUS")) {
        c->cmd = S_STATUS;
    } else if (u_eq(w, "PIN")) {
        if (n >= 3 && pin_valid(tok[2])) { u_copy(c->arg, tok[2], sizeof c->arg); c->cmd = S_NEWPIN; }
    } else if (u_eq(w, "OWNER")) {
        c->cmd = S_OWNER;
    } else if (u_eq(w, "ID")) {                       /* extension: <PIN> ID 919876543210 */
        if (n >= 3 && sender_is_person(tok[2])) { u_digits_only(c->arg, tok[2], sizeof c->arg); c->cmd = S_ID; }
    } else if (u_eq(w, "RESTORE")) {                  /* extension: <PIN> RESTORE ON|OFF */
        if (n >= 3 && u_eq(tok[2], "ON")) { c->flag = 1; c->cmd = S_RESTORE; }
        else if (n >= 3 && u_eq(tok[2], "OFF")) { c->flag = 0; c->cmd = S_RESTORE; }
    }
}

void sms_state(char *out, uint16_t cap, uint8_t sw, int16_t rssi)
{
    sbuf b; sb_init(&b, out, cap);
    for (uint8_t i = 0; i < CHANNELS; i++) {
        if (i) sb_c(&b, ' ');
        sb_s(&b, "SW"); sb_c(&b, (char)('1' + i));
        sb_s(&b, (sw >> i) & 1 ? ":ON" : ":OFF");
    }
    sb_s(&b, " RSSI:"); sb_i(&b, rssi);
}
