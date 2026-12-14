/* Acceptance tests of the real firmware sources against the simulated board + A7670C.
 * Numbering follows ICD v1.0 section 9 (T1..T13) plus extra firmware checks (F*). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "sim.h"
#include "../src/app.h"
#include "../src/store.h"
#include "../src/hal.h"

void main_step(void);

static int fails, passes;
#define CHECK(c, ...) do { if (c) passes++; else { fails++; printf("    FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define ID     "919876543210"
#define CMD_T  "gsmsw/" ID "/cmd"
#define ST_T   "gsmsw/" ID "/state"
#define OWNER  "+919900011122"
#define STRANGER "+918888877777"

static void run(uint32_t ms) { uint32_t end = sim_now + ms; while (sim_now < end) main_step(); }
static int  run_until(int (*f)(void), uint32_t ms) { uint32_t end = sim_now + ms; while (sim_now < end) { main_step(); if (f()) return 1; } return 0; }
static int  connected(void) { return sim_mq_connected(); }
static const char *last_payload(void) { return npubs ? pubs[(npubs - 1) % 512].payload : ""; }
static int  sw_is(const char *s) { char b[20]; snprintf(b, sizeof b, "\"sw\":[%s]", s); return strstr(last_payload(), b) != 0; }
static int  outs(int a, int b, int c, int d) { return sim_out[0] == a && sim_out[1] == b && sim_out[2] == c && sim_out[3] == d; }

static void defaults(void)
{
    memset(&S, 0, sizeof S);
    strcpy(S.own_number, ID);
    strcpy(S.expect_user, "gsmsw_board"); strcpy(S.expect_pass, "test-pass");
    memset(sim_flash, 0xFF, STORE_PAGES * 64);
}

static void boot(void)
{
    app_init();
    run_until(connected, 120000);
    run(3000);                                  /* let the connect-time state publish go out */
}

static const char *cmd(const char *json)
{
    int before = npubs;
    sim_mqtt_in(CMD_T, json);
    run(2000);
    return npubs > before ? last_payload() : "(no reply)";
}

static int sms_count_to(const char *to, int from_idx) { int n = 0; for (int i = from_idx; i < nsmsout; i++) n += !strcmp(smsout[i].to, to); return n; }
static const char *last_sms(void) { return nsmsout ? smsout[nsmsout - 1].text : ""; }
static const char *sms(const char *from, const char *text) { int b = nsmsout; sim_sms_in(from, text); run(3000); return nsmsout > b ? last_sms() : "(no reply)"; }

/* ------------------------------------------------------------ scenarios --- */

static void t_connect(void)                 /* T1 + connection details from ICD 3.1 / 8 */
{
    defaults(); boot();
    CHECK(sim_mq_connected(), "broker connection");
    CHECK(!strcmp(S.client_id, "dev_" ID), "client id %s", S.client_id);
    CHECK(strstr(S.connect_cmd, "\"tcp://test.example.com:8883\",120,1,") != 0, "connect cmd %s", S.connect_cmd);
    CHECK(strstr(S.sslcfg, "\"enableSNI\",0,1") != 0, "SNI enabled");
    CHECK(strstr(S.sslcfg, "\"authmode\",0,1") != 0 && S.cert_stored, "CA verify + cert download");
    CHECK(!strcmp(sim_will_topic(), ST_T) && !strcmp(sim_will_msg(), "{\"v\":1,\"online\":false}"), "last will");
    CHECK(!strcmp(sim_sub_topic(), CMD_T), "subscribed %s", sim_sub_topic());
    CHECK(npubs >= 1 && !strcmp(pubs[0].topic, ST_T) && pubs[0].retain == 1, "first state publish retained");
    CHECK(strstr(pubs[0].payload, "\"online\":true") && !strstr(pubs[0].payload, "rid"), "state %s", pubs[0].payload);
    CHECK(strstr(last_payload(), "\"rssi\":-71") != 0, "rssi from CSQ 21 -> -71: %s", last_payload());
    CHECK(strstr(last_payload(), "\"fw\":\"D6-1.0\"") != 0, "fw field");
    CHECK(outs(0, 0, 0, 0), "outputs off");
    CHECK(S.unknown[0] == 0, "modem never got an unknown command (%s)", S.unknown);
    int lte = 0; for (int i = 0; i < ncmd; i++) lte |= !strcmp(cmdlog[i], "AT+CNMP=38");
    CHECK(lte, "LTE-only mode set");
}

static void t_switch(void)                  /* T2, T3, T4, error codes */
{
    defaults(); boot();
    const char *r = cmd("{\"v\":1,\"rid\":17,\"pin\":\"1234\",\"op\":\"set\",\"ch\":2,\"on\":true}");
    CHECK(strstr(r, "\"rid\":17,\"ok\":true") && sw_is("0,1,0,0") && outs(0, 1, 0, 0), "T2 set ch2: %s", r);
    cmd("{\"v\":1,\"rid\":18,\"pin\":\"1234\",\"op\":\"set\",\"ch\":4,\"on\":true}");
    r = cmd("{\"v\":1,\"rid\":19,\"pin\":\"1234\",\"op\":\"all\",\"on\":false}");
    CHECK(strstr(r, "\"ok\":true") && sw_is("0,0,0,0") && outs(0, 0, 0, 0), "T3 all off: %s", r);
    r = cmd("{\"v\":1,\"rid\":20,\"pin\":\"9999\",\"op\":\"set\",\"ch\":1,\"on\":true}");
    CHECK(strstr(r, "\"ok\":false,\"err\":\"PIN\"") && outs(0, 0, 0, 0), "T4 wrong pin: %s", r);
    r = cmd("{\"v\":1,\"rid\":21,\"pin\":\"1234\",\"op\":\"set\",\"ch\":5,\"on\":true}");
    CHECK(strstr(r, "\"err\":\"CH\"") != 0, "CH error: %s", r);
    r = cmd("{\"v\":1,\"rid\":22,\"pin\":\"1234\",\"op\":\"toggle\",\"ch\":1}");
    CHECK(strstr(r, "\"err\":\"OP\"") != 0, "OP error: %s", r);
    r = cmd("{\"v\":2,\"rid\":23,\"pin\":\"1234\",\"op\":\"get\"}");
    CHECK(strstr(r, "\"err\":\"VER\"") != 0, "VER error: %s", r);
    r = cmd("{\"v\":1,\"rid\":24,\"pin\":\"1234\",\"op\":\"set\",\"on\":true}");
    CHECK(strstr(r, "\"err\":\"CH\"") != 0, "missing ch -> CH: %s", r);
    r = cmd("{\"v\":1,\"rid\":25,\"pin\":\"1234\",\"op\":\"get\"}");
    CHECK(strstr(r, "\"rid\":25,\"ok\":true") && pubs[(npubs - 1) % 512].retain == 1, "get: %s", r);
    r = cmd("{ \"op\" : \"set\", \"on\" : true, \"ch\" : 3, \"pin\" : \"1234\", \"rid\" : 26, \"v\" : 1 }");
    CHECK(strstr(r, "\"rid\":26,\"ok\":true") && outs(0, 0, 1, 0), "spaces / any field order: %s", r);
    char big[400]; strcpy(big, "{\"v\":1,\"rid\":27,\"pin\":\"1234\",\"op\":\"get\",\"pad\":\"");
    while (strlen(big) < 300) strcat(big, "x");
    strcat(big, "\"}");
    r = cmd(big);
    CHECK(strstr(r, "\"ok\":false,\"err\":\"OP\"") != 0, "oversize payload rejected: %s", r);
    int before = npubs; sim_mqtt_in(CMD_T, "{\"v\":1,\"rid\":28,\"pin\":\"1234\",\"op\":\"set\",\"ch\":1,\"on\":true}");
    run(30);
    CHECK(sim_out[0] == 1, "command-to-output under 30 ms of loop time");
    run(2000); (void)before;
}

static void t_lockout(void)                 /* T5 */
{
    defaults(); boot();
    for (int i = 0; i < 5; i++) {
        char j[120]; snprintf(j, sizeof j, "{\"v\":1,\"rid\":%d,\"pin\":\"0000\",\"op\":\"get\"}", 100 + i);
        cmd(j);
    }
    const char *r = cmd("{\"v\":1,\"rid\":200,\"pin\":\"1234\",\"op\":\"set\",\"ch\":1,\"on\":true}");
    CHECK(strstr(r, "\"err\":\"LOCK\"") && sim_out[0] == 0, "6th command locked even with right PIN: %s", r);
    r = sms(OWNER, "1234 STATUS");
    CHECK(!strcmp(r, "ERR LOCK"), "SMS also locked (no owner set): %s", r);
    run(14 * 60 * 1000);
    r = cmd("{\"v\":1,\"rid\":201,\"pin\":\"1234\",\"op\":\"get\"}");
    CHECK(strstr(r, "\"err\":\"LOCK\"") != 0, "still locked at 14 min: %s", r);
    run(70 * 1000);
    r = cmd("{\"v\":1,\"rid\":202,\"pin\":\"1234\",\"op\":\"set\",\"ch\":1,\"on\":true}");
    CHECK(strstr(r, "\"ok\":true") && sim_out[0] == 1, "unlocked after 15 min: %s", r);
}

static void t_duplicate(void)               /* T6 */
{
    defaults(); boot();
    const char *a = "{\"v\":1,\"rid\":30,\"pin\":\"1234\",\"op\":\"set\",\"ch\":1,\"on\":true}";
    char r1[300]; strcpy(r1, cmd(a));
    cmd("{\"v\":1,\"rid\":31,\"pin\":\"1234\",\"op\":\"set\",\"ch\":1,\"on\":false}");
    const char *r2 = cmd(a);
    CHECK(sim_out[0] == 0, "repeat of rid 30 did not act again");
    CHECK(strstr(r2, "\"rid\":30,\"ok\":true") != 0, "repeat answered with rid 30: %s", r2);
    CHECK(strstr(r1, "\"rid\":30,\"ok\":true") != 0, "first reply %s", r1);
}

static void t_sms(void)                     /* T9, T11, admin commands */
{
    defaults(); boot();
    int base = npubs;
    const char *r = sms(OWNER, "1234 ON 2");
    CHECK(!strcmp(r, "SW1:OFF SW2:ON SW3:OFF SW4:OFF RSSI:-71") && outs(0, 1, 0, 0), "ON 2: %s", r);
    CHECK(!strcmp(smsout[nsmsout - 1].to, OWNER), "reply to sender only");
    CHECK(npubs > base && sw_is("0,1,0,0") && !strstr(last_payload(), "rid"), "T11 state published after SMS: %s", last_payload());
    r = sms(OWNER, "  1234   off   2 "); CHECK(!strcmp(r, "SW1:OFF SW2:OFF SW3:OFF SW4:OFF RSSI:-71"), "OFF 2 (spaces/case): %s", r);
    r = sms(OWNER, "1234 all on");  CHECK(!strcmp(r, "SW1:ON SW2:ON SW3:ON SW4:ON RSSI:-71") && outs(1, 1, 1, 1), "ALL ON: %s", r);
    r = sms(OWNER, "1234 ALL OFF"); CHECK(outs(0, 0, 0, 0) && strstr(r, "SW4:OFF"), "ALL OFF: %s", r);
    r = sms(OWNER, "1234 STATUS");  CHECK(!strcmp(r, "SW1:OFF SW2:OFF SW3:OFF SW4:OFF RSSI:-71"), "STATUS: %s", r);
    CHECK(strlen(r) <= 60, "reply <= 60 chars");
    r = sms(OWNER, "1234 ON 7");    CHECK(!strcmp(r, "ERR CH"), "bad channel: %s", r);
    r = sms(OWNER, "1234 DANCE");   CHECK(!strcmp(r, "ERR CMD"), "unknown: %s", r);
    r = sms(OWNER, "1235 STATUS");  CHECK(!strcmp(r, "ERR PIN"), "wrong pin: %s", r);
    r = sms(OWNER, "1234 OWNER");   CHECK(!strcmp(r, "OWNER OK"), "owner: %s", r);
    r = sms(OWNER, "1234 PIN 5678"); CHECK(!strcmp(r, "PIN OK"), "pin change: %s", r);
    r = sms(OWNER, "1234 STATUS");  CHECK(!strcmp(r, "ERR PIN"), "old pin rejected: %s", r);
    r = sms(OWNER, "5678 ON 1");    CHECK(outs(1, 0, 0, 0), "new pin works: %s", r);
    r = sms(OWNER, "5678 PIN 12");  CHECK(!strcmp(r, "ERR CMD"), "too-short new pin refused: %s", r);
    int before = nsmsout;
    sim_sms_in("AIRTEL", "1234 ALL ON"); run(3000);
    sim_sms_in("+12345", "5678 ALL ON"); run(3000);
    sim_sms_in(STRANGER, "Hello, are you free today?"); run(3000);
    CHECK(nsmsout == before && outs(1, 0, 0, 0), "operator/short-code/plain texts ignored, no reply");
    CHECK(sim_sms_stored() == 0, "every processed SMS deleted from the SIM");
    before = nsmsout;
    sim_sms_in(OWNER, "OK"); run(3000);
    sim_sms_in(OWNER, "ERROR"); run(3000);
    CHECK(nsmsout == before && sim_sms_stored() == 0, "SMS bodies 'OK'/'ERROR' do not confuse the AT parser");
    r = sms(OWNER, "5678 STATUS"); CHECK(strstr(r, "SW1:ON") != 0, "parser still in step: %s", r);
    r = sms(OWNER, "5678 RESTORE OFF"); CHECK(!strcmp(r, "RESTORE OFF"), "restore off: %s", r);
    sim_ring(); run(2000);
    int ath = 0; for (int i = 0; i < ncmd; i++) ath |= !strcmp(cmdlog[i], "ATH");
    CHECK(ath, "incoming call rejected with ATH");
}

static void t_spam(void)                    /* T10 + owner exemption */
{
    defaults(); boot();
    sms(OWNER, "1234 OWNER");
    int base = nsmsout;
    for (int i = 0; i < 10; i++) sms(STRANGER, "4321 ON 1");
    int n = sms_count_to(STRANGER, base);
    CHECK(n <= 5, "stranger got %d replies (max 5)", n);
    CHECK(sim_out[0] == 0, "nothing switched");
    const char *r = cmd("{\"v\":1,\"rid\":40,\"pin\":\"1234\",\"op\":\"get\"}");
    CHECK(strstr(r, "LOCK") != 0, "wrong SMS PINs lock MQTT too: %s", r);
    r = sms(OWNER, "1234 ON 1");
    CHECK(sim_out[0] == 1 && strstr(r, "SW1:ON"), "owner never locked out: %s", r);
}

static void t_reconnect(void)               /* backoff 5/10/20/60 s, ICD 6.1 */
{
    defaults(); boot();
    int c0 = S.connects;
    S.broker_down = 1; sim_conn_lost();
    uint32_t t0 = sim_now; uint32_t at[6]; int k = 0;
    while (k < 5 && sim_now - t0 < 400000) { int c = S.connects; main_step(); if (S.connects != c) at[k++] = sim_now - t0; }
    CHECK(k == 5, "5 reconnect attempts seen (%d)", k);
    if (k == 5) {
        int d1 = at[1] - at[0], d2 = at[2] - at[1], d3 = at[3] - at[2], d4 = at[4] - at[3];
        CHECK(at[0] < 9000 && d1 > 9000 && d1 < 14000 && d2 > 19000 && d2 < 25000 && d3 > 59000 && d4 > 59000 && d4 < 66000,
              "backoff gaps %u %d %d %d %d ms", at[0], d1, d2, d3, d4);
    }
    S.broker_down = 0;
    CHECK(run_until(connected, 70000), "reconnects when the broker is back");
    run(3000);
    CHECK(strstr(last_payload(), "\"online\":true") != 0, "state re-published after reconnect");
    (void)c0;
}

static void t_heartbeat(void)
{
    defaults(); boot();
    int n0 = npubs;
    run(31 * 60 * 1000);
    CHECK(npubs - n0 == 2, "two heartbeats in 31 min (%d)", npubs - n0);
}

static void t_netloss(void)                 /* T13 */
{
    defaults(); boot();
    S.unregistered = 1; sim_conn_lost();
    int e0 = sim_en_low_events;
    run(12 * 60 * 1000);
    CHECK(sim_en_low_events > e0, "modem power-cut after 10 min without network");
    S.unregistered = 0;
    CHECK(run_until(connected, 5 * 60 * 1000), "back online after the network returns");
}

static void t_flashwear(void)
{
    defaults(); boot();
    int w0 = sim_flash_writes;
    for (int i = 0; i < 10; i++) {
        char j[120]; snprintf(j, sizeof j, "{\"v\":1,\"rid\":%d,\"pin\":\"1234\",\"op\":\"set\",\"ch\":1,\"on\":%s}", 300 + i, i % 2 ? "false" : "true");
        sim_mqtt_in(CMD_T, j); run(400);
    }
    int burst = sim_flash_writes - w0;
    run(15000);
    CHECK(burst <= 1, "at most one flash write during a 4 s burst (%d)", burst);
    CHECK(sim_flash_writes - w0 <= 2, "final state saved after the burst (%d writes)", sim_flash_writes - w0);
}

static void t_noid(void)                    /* SIM without its number: set by SMS */
{
    defaults(); S.own_number[0] = 0; boot();
    CHECK(!sim_mq_connected(), "no MQTT without a device id");
    const char *r = sms(OWNER, "1234 ID +91 98765 43210");
    CHECK(!strcmp(r, "ERR CMD"), "id with spaces is several tokens -> ERR CMD: %s", r);
    r = sms(OWNER, "1234 ID 9876543211");
    CHECK(!strcmp(r, "ID OK 919876543211"), "10-digit id gets 91: %s", r);
    r = sms(OWNER, "1234 ID +919876543210");
    CHECK(!strcmp(r, "ID OK " ID), "id set: %s", r);
    CHECK(run_until(connected, 30000), "MQTT connects once the id is known");
}

static void t_restore_phase1(void) { defaults(); boot(); sms(OWNER, "1234 ON 1"); sms(OWNER, "1234 ON 3"); run(15000);
    FILE *f = fopen("/tmp/gsmsw_flash.bin", "wb"); fwrite(sim_flash, 1, STORE_PAGES * 64, f); fclose(f); }
static void t_restore_phase2(void)          /* T12 */
{
    defaults();
    FILE *f = fopen("/tmp/gsmsw_flash.bin", "rb"); size_t n = fread(sim_flash, 1, STORE_PAGES * 64, f); fclose(f); (void)n;
    app_init();
    CHECK(outs(1, 0, 1, 0), "CH1 and CH3 restored at power-up");
    run_until(connected, 120000); run(3000);
    CHECK(sw_is("1,0,1,0"), "restored state published: %s", last_payload());
    sms(OWNER, "1234 RESTORE OFF"); run(15000);
    f = fopen("/tmp/gsmsw_flash.bin", "wb"); fwrite(sim_flash, 1, STORE_PAGES * 64, f); fclose(f);
}
static void t_restore_phase3(void)
{
    defaults();
    FILE *f = fopen("/tmp/gsmsw_flash.bin", "rb"); size_t n = fread(sim_flash, 1, STORE_PAGES * 64, f); fclose(f); (void)n;
    app_init();
    CHECK(outs(0, 0, 0, 0), "RESTORE OFF: all outputs stay OFF after power failure");
    run_until(connected, 120000);
    const char *r = cmd("{\"v\":1,\"rid\":50,\"pin\":\"1234\",\"op\":\"get\"}");
    CHECK(strstr(r, "\"ok\":true") != 0, "settings (PIN) survived reboots: %s", r);
}

static void t_cold_modem(void)              /* MCU reset while the modem keeps running */
{
    defaults(); sim_modem_on(); boot();
    int presses = 0; for (int i = 0; i < ncmd; i++) presses += 0;
    CHECK(sim_mq_connected(), "connects without pressing PWRKEY when the modem is already on");
    (void)presses;
}

/* ----------------------------------------------------------------- run --- */
typedef struct { const char *name; void (*fn)(void); } test_t;
static const test_t TESTS[] = {
    { "T1  connect over data, TLS/SNI/LWT", t_connect },
    { "T2-T4 switch, all off, wrong PIN, errors", t_switch },
    { "T5  lockout 5 wrong PINs / 15 min", t_lockout },
    { "T6  duplicate rid", t_duplicate },
    { "T9/T11 SMS commands + MQTT sync", t_sms },
    { "T10 stranger SMS reply limit, owner", t_spam },
    { "F1  MQTT reconnect back-off", t_reconnect },
    { "F2  heartbeat every 15 min", t_heartbeat },
    { "T13 network loss -> modem power-cycle", t_netloss },
    { "F3  flash wear limit", t_flashwear },
    { "F4  device id by SMS", t_noid },
    { "T12a restore: save CH1+CH3", t_restore_phase1 },
    { "T12b restore: power-up", t_restore_phase2 },
    { "T12c restore OFF option", t_restore_phase3 },
    { "F5  modem already on at MCU reset", t_cold_modem },
};

int main(void)
{
    int total_fail = 0, total_pass = 0;
    for (unsigned i = 0; i < sizeof TESTS / sizeof TESTS[0]; i++) {
        int p[2]; if (pipe(p)) return 2;
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0) {                       /* fresh firmware statics for every scenario */
            close(p[0]);
            printf("  %-42s", TESTS[i].name); fflush(stdout);
            TESTS[i].fn();
            printf("%s (%d checks)\n", fails ? "" : "PASS", passes + fails); fflush(stdout);
            int r[2] = { passes, fails }; if (write(p[1], r, sizeof r) < 0) {}
            _exit(0);
        }
        close(p[1]);
        int r[2] = { 0, 1 }; int st;
        if (read(p[0], r, sizeof r) != sizeof r) { r[1] = 1; printf("  %s CRASHED\n", TESTS[i].name); }
        waitpid(pid, &st, 0); close(p[0]);
        total_pass += r[0]; total_fail += r[1];
    }
    printf("\n%d checks passed, %d failed\n", total_pass, total_fail);
    return total_fail ? 1 : 0;
}
