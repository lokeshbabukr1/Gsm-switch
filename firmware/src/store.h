/* Persistent settings + last output state, 64-byte record rotated over 16 flash pages
 * (wear levelling: 16 x ~10k erase cycles = ~160k saves). */
#ifndef STORE_H
#define STORE_H
#include <stdint.h>

#define REC_MAGIC 0x6D53u

typedef struct {
    uint16_t magic;
    uint16_t seq;        /* increases by 1 per save; newest valid record wins */
    uint8_t  sw;         /* bit n = channel n+1 ON */
    uint8_t  flags;      /* bit0 = restore after power failure */
    char     pin[7];     /* 4..6 digits */
    char     owner[16];  /* owner phone, digits only, "" = none */
    char     id[16];     /* device id = board SIM number with country code */
    uint8_t  rsv[17];
    uint16_t crc;
} rec_t;

#define FLAG_RESTORE 0x01

typedef char rec_size_check[(sizeof(rec_t) == 64) ? 1 : -1];

extern rec_t g_rec;
void store_load(void);   /* fills g_rec (defaults if flash empty/corrupt) */
int  store_save(void);   /* writes g_rec to the next page; 0 = ok */
#endif
