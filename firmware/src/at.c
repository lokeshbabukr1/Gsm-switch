#include "at.h"
#include "hal.h"
#include "util.h"

#define LINE_MAX 172                     /* one SMS (160 chars) + slack */

static char     line[LINE_MAX];
static uint8_t  llen, lovf;

static int8_t   final_rc = 1;            /* 1 = waiting, else AT_OK / AT_ERR */
static at_line_fn resp_cb;
static uint8_t  want_prompt, got_prompt;

static const char *wait_pfx;
static char    *wait_out;
static uint8_t  wait_cap, wait_hit;

static char    *cap_buf;                 /* raw capture of the next line (SMS body) */
static uint16_t cap_cap;
static uint8_t  cap_armed;

static uint8_t  mq_next;                 /* 1 = next line is the MQTT topic, 2 = payload */

uint8_t  g_smsq[SMSQ_N];
uint8_t  g_smsq_n;
char     g_mq_topic[40];
char     g_mq_payload[161];
uint8_t  g_mq_rx, g_mq_rx_bad, g_mq_lost, g_ring;

static void copy_line(char *dst, uint16_t cap) { u_copy(dst, line, cap); }

static uint16_t num_after_comma(const char *s)
{
    const char *c = 0;
    for (; *s; s++) if (*s == ',') c = s;
    if (!c) return 0;
    uint8_t ok; return (uint16_t)u_atoi(c + 1, 0, &ok);
}

static int urc(void)
{
    if (u_starts(line, "+CMTI:")) {                       /* +CMTI: "SM",3 */
        uint8_t idx = (uint8_t)num_after_comma(line);
        for (uint8_t i = 0; i < g_smsq_n; i++) if (g_smsq[i] == idx) return 1;
        if (g_smsq_n < SMSQ_N) g_smsq[g_smsq_n++] = idx;
        return 1;
    }
    if (u_starts(line, "+CMQTTRXSTART:")) { g_mq_rx_bad = 0; g_mq_topic[0] = 0; g_mq_payload[0] = 0; return 1; }
    if (u_starts(line, "+CMQTTRXTOPIC:"))  { mq_next = 1; return 1; }
    if (u_starts(line, "+CMQTTRXPAYLOAD:")) {
        if (num_after_comma(line) >= sizeof g_mq_payload) g_mq_rx_bad = 1;
        mq_next = 2; return 1;
    }
    if (u_starts(line, "+CMQTTRXEND:"))    { g_mq_rx = 1; return 1; }
    if (u_starts(line, "+CMQTTCONNLOST:") || u_starts(line, "+CMQTTNONET")) { g_mq_lost = 1; return 1; }
    if (u_eq(line, "RING") || u_starts(line, "+CLIP:")) { g_ring = 1; return 1; }
    /* power-up noise and other URCs we do not need */
    if (u_starts(line, "*ATREADY") || u_starts(line, "PB DONE") || u_starts(line, "SMS DONE") ||
        (u_starts(line, "+CPIN: READY") && !resp_cb)) return 1;
    return 0;
}

static void dispatch(void)
{
    line[llen] = 0;
    if (mq_next == 1) { copy_line(g_mq_topic, sizeof g_mq_topic); mq_next = 0; return; }
    if (mq_next == 2) { if (lovf) g_mq_rx_bad = 1; copy_line(g_mq_payload, sizeof g_mq_payload); mq_next = 0; return; }  /* truncated if bad */
    if (cap_armed)    { copy_line(cap_buf, cap_cap); cap_armed = 0; return; }
    if (wait_pfx && !wait_hit && u_starts(line, wait_pfx)) { copy_line(wait_out, wait_cap); wait_hit = 1; return; }
    if (u_eq(line, "OK")) { final_rc = AT_OK; return; }
    if (u_eq(line, "ERROR") || u_starts(line, "+CME ERROR") || u_starts(line, "+CMS ERROR")) { final_rc = AT_ERR; return; }
    if (urc()) return;
    if (resp_cb) resp_cb(line);
}

void at_poll(void)
{
    int c;
    while ((c = hal_uart_getc()) >= 0) {
        if (want_prompt && llen == 0 && c == '>') { got_prompt = 1; continue; }
        if (c == '\r') continue;
        if (c == '\n') { if (llen) dispatch(); llen = 0; lovf = 0; continue; }
        if (llen < LINE_MAX - 1) line[llen++] = (char)c; else lovf = 1;
    }
}

void at_capture_next(char *buf, uint16_t cap) { cap_buf = buf; cap_cap = cap; cap_armed = 1; buf[0] = 0; }

static int8_t wait_final(uint32_t t0, uint32_t timeout_ms)
{
    while (final_rc == 1) {
        at_poll();
        hal_wdt_feed();
        if (hal_ms() - t0 > timeout_ms) { final_rc = AT_TIMEOUT; break; }
    }
    return final_rc;
}

static void send_cmd(const char *cmd)
{
    hal_uart_write(cmd, u_len(cmd));
    hal_uart_write("\r", 1);
}

int8_t at_cmd(const char *cmd, uint32_t timeout_ms, at_line_fn cb)
{
    at_poll();                                   /* deliver anything already received */
    resp_cb = cb; final_rc = 1;
    send_cmd(cmd);
    int8_t rc = wait_final(hal_ms(), timeout_ms);
    resp_cb = 0; cap_armed = 0;
    return rc;
}

int8_t at_cmd_data(const char *cmd, const char *data, uint16_t len, uint8_t ctrlz, uint32_t timeout_ms)
{
    at_poll();
    resp_cb = 0; final_rc = 1; want_prompt = 1; got_prompt = 0;
    send_cmd(cmd);
    uint32_t t0 = hal_ms();
    while (!got_prompt && final_rc == 1) {       /* an ERROR instead of '>' ends the wait */
        at_poll(); hal_wdt_feed();
        if (hal_ms() - t0 > 5000) break;
    }
    want_prompt = 0;
    if (!got_prompt) return final_rc == 1 ? AT_TIMEOUT : final_rc;
    hal_uart_write(data, len);
    if (ctrlz) hal_uart_write("\x1A", 1);
    return wait_final(hal_ms(), timeout_ms);
}

void at_wait_arm(const char *prefix, char *out, uint8_t cap)
{
    wait_pfx = prefix; wait_out = out; wait_cap = cap; wait_hit = 0; out[0] = 0;
}

int8_t at_wait(const char *prefix, uint32_t timeout_ms, char *out, uint8_t cap)
{
    if (wait_pfx != prefix) at_wait_arm(prefix, out, cap);  /* not armed before the command */
    uint32_t t0 = hal_ms();
    while (!wait_hit) {
        at_poll(); hal_wdt_feed();
        if (hal_ms() - t0 > timeout_ms) break;
    }
    int8_t rc = wait_hit ? AT_OK : AT_TIMEOUT;
    wait_pfx = 0;
    return rc;
}
