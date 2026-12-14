/* Small string helpers - no libc on the MCU. */
#ifndef UTIL_H
#define UTIL_H
#include <stdint.h>
#include <stddef.h>

/* Bounded string builder. ovf is set if anything was cut. */
typedef struct { char *b; uint16_t n, cap; uint8_t ovf; } sbuf;
void sb_init(sbuf *s, char *buf, uint16_t cap);
void sb_c(sbuf *s, char c);
void sb_s(sbuf *s, const char *str);
void sb_n(sbuf *s, const char *str, uint16_t n);
void sb_i(sbuf *s, int32_t v);
void sb_u(sbuf *s, uint32_t v);

uint16_t u_len(const char *s);
int  u_eq(const char *a, const char *b);
int  u_starts(const char *s, const char *prefix);
int  u_has(const char *s, const char *needle);           /* substring test */
void u_copy(char *dst, const char *src, uint16_t cap);   /* always terminates */
int  u_digit(char c);
char u_up(char c);
/* parse optional '-' and decimal digits; *ok = 1 if at least one digit */
int32_t u_atoi(const char *s, const char **end, uint8_t *ok);
/* compare the last 10 digits of two phone numbers ("+91 98..." == "9198...") */
int  u_same_phone(const char *a, const char *b);
/* device id from a phone number: digits only, 10-digit local numbers get country code 91 */
void u_phone_id(char *dst, const char *src, uint8_t cap);
/* copy digits only (drops '+', spaces); returns count */
uint8_t u_digits_only(char *dst, const char *src, uint8_t cap);

#ifdef HOST_TEST
#include <string.h>
#else
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int   memcmp(const void *a, const void *b, size_t n);
#endif
#endif
