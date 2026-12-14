/* GSM Switch Rev D.6 firmware - build configuration.
 * Values follow the App <-> Device ICD v1.0 (docs/GSM_Switch_RevD6_App_Device_ICD.pdf).
 * Per-site secrets (broker host, board login, APN, default PIN) live in secrets.h,
 * which is NOT in git. Copy secrets.example.h to secrets.h, or let CI generate it. */
#ifndef CONFIG_H
#define CONFIG_H

#define FW_VERSION          "D6-1.0"
#define PROTO_V             1
#define CHANNELS            4

/* ---- MQTT (ICD 3.1) ---- */
#define TOPIC_ROOT          "gsmsw"
#define MQTT_KEEPALIVE_S    120
#define HEARTBEAT_MS        (15UL * 60UL * 1000UL)   /* state publish every 15 min */

/* ---- network / modem ---- */
#define NET_WATCHDOG_MS     (10UL * 60UL * 1000UL)   /* no registration 10 min -> power-cycle */
#define MODEM_OFF_MS        5000UL                   /* VBAT cut time on power-cycle */
#define CSQ_PERIOD_MS       60000UL                  /* signal + registration poll */

/* ---- storage (ICD 6.3) ---- */
#define SAVE_MIN_MS         10000UL                  /* flash write at most once per 10 s */

/* ---- security (ICD 7) ---- */
#define LOCK_FAILS          5                        /* wrong PINs ...            */
#define LOCK_WINDOW_S       3600UL                   /* ... within 60 min ...     */
#define LOCK_TIME_S         900UL                    /* ... lock for 15 min       */
#define SMS_ERR_REPLIES     5                        /* max error replies / number / hour */

/* ---- restore after power failure (ICD 6.3) ---- */
#ifndef RESTORE_DEFAULT
#define RESTORE_DEFAULT     1                        /* 1 = restore last state, 0 = all OFF */
#endif
#define RESTORE_STAGGER_MS  300UL                    /* gap between channels on restore (inrush) */

#ifdef HOST_TEST
#include "test_secrets.h"           /* PC tests: test/test_secrets.h */
#else
#include "secrets.h"
#endif

#ifndef BROKER_PORT
#define BROKER_PORT         8883
#endif
#ifndef APN
#define APN                 ""                       /* "" = use the network default bearer */
#endif
#ifndef DEFAULT_PIN
#define DEFAULT_PIN         "1234"
#endif
#ifndef DEVICE_ID
#define DEVICE_ID           ""                       /* "" = read from SIM (AT+CNUM) or set by SMS */
#endif

/* CA certificate for the broker (PEM). Generate with tools/pem2h.py certs/ca.pem.
 * Without it the board still uses TLS but does not verify the server (prototype only). */
#ifdef HOST_TEST
#  include "test_ca_cert.h"
#elif defined(__has_include)
#  if __has_include("ca_cert.h")
#    include "ca_cert.h"
#  endif
#endif

#endif
