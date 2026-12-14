/* ICD v1.0 message formats: MQTT JSON (section 4) and SMS text (section 5).
 * Pure functions, no hardware access - unit tested on the PC. */
#ifndef PROTO_H
#define PROTO_H
#include <stdint.h>

enum { OP_NONE = 0, OP_SET, OP_ALL, OP_GET, OP_BAD };

typedef struct {
    int32_t v;        /* -1 = missing */
    int32_t rid;      /* -1 = missing or out of range */
    char    pin[8];   /* "" = missing */
    uint8_t op;       /* OP_* (OP_NONE = missing) */
    int32_t ch;       /* -1 = missing; any other value is checked by the caller */
    int8_t  on;       /* -1 = missing, 0, 1 */
} mcmd_t;

void json_parse_cmd(const char *s, mcmd_t *c);

/* Builds {"v":1[,"rid":n,"ok":b[,"err":"X"]],"online":true,"sw":[..],"rssi":n,"up":n,"fw":"..."} */
void json_state(char *out, uint16_t cap, int32_t rid, uint8_t ok, const char *err,
                uint8_t sw, int16_t rssi, uint32_t up);

enum { S_IGNORE = 0, S_ON, S_OFF, S_ALLON, S_ALLOFF, S_STATUS,
       S_NEWPIN, S_OWNER, S_ID, S_RESTORE, S_BADCMD, S_BADCH };

typedef struct {
    char    pin[8];
    uint8_t cmd;       /* S_* */
    int8_t  ch;        /* 1..4 for S_ON / S_OFF */
    int8_t  flag;      /* S_RESTORE: 1 = ON, 0 = OFF */
    char    arg[17];   /* S_NEWPIN new PIN, S_ID number */
} scmd_t;

void sms_parse(const char *text, scmd_t *c);
/* "SW1:OFF SW2:ON SW3:OFF SW4:OFF RSSI:-71" */
void sms_state(char *out, uint16_t cap, uint8_t sw, int16_t rssi);

int  pin_valid(const char *p);         /* 4..6 digits */
int  sender_is_person(const char *s);  /* +/digits, >= 10 digits (not a short code / alpha sender) */
#endif
