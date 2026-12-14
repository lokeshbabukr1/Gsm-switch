#include "util.h"

void sb_init(sbuf *s, char *buf, uint16_t cap) { s->b = buf; s->n = 0; s->cap = cap; s->ovf = 0; buf[0] = 0; }

void sb_c(sbuf *s, char c)
{
    if (s->n + 1 < s->cap) { s->b[s->n++] = c; s->b[s->n] = 0; }
    else s->ovf = 1;
}
void sb_s(sbuf *s, const char *str) { while (*str) sb_c(s, *str++); }
void sb_n(sbuf *s, const char *str, uint16_t n) { while (n--) sb_c(s, *str++); }

void sb_u(sbuf *s, uint32_t v)
{
    char t[11]; uint8_t i = 0;
    do { t[i++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (i) sb_c(s, t[--i]);
}
void sb_i(sbuf *s, int32_t v)
{
    if (v < 0) { sb_c(s, '-'); sb_u(s, (uint32_t)(-v)); }
    else sb_u(s, (uint32_t)v);
}

uint16_t u_len(const char *s) { uint16_t n = 0; while (s[n]) n++; return n; }
int u_eq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
int u_starts(const char *s, const char *p) { while (*p) if (*s++ != *p++) return 0; return 1; }
int u_has(const char *s, const char *n) { for (; *s; s++) if (u_starts(s, n)) return 1; return 0; }
void u_copy(char *d, const char *s, uint16_t cap)
{
    if (!cap) return;
    while (*s && cap > 1) { *d++ = *s++; cap--; }
    *d = 0;
}
int u_digit(char c) { return c >= '0' && c <= '9'; }
char u_up(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }

int32_t u_atoi(const char *s, const char **end, uint8_t *ok)
{
    int32_t v = 0; int neg = 0; *ok = 0;
    if (*s == '-') { neg = 1; s++; }
    while (u_digit(*s)) {
        if (v < 100000000) v = v * 10 + (*s - '0');
        else v = 999999999;          /* clamp: avoid overflow on hostile input */
        s++; *ok = 1;
    }
    if (end) *end = s;
    return neg ? -v : v;
}

uint8_t u_digits_only(char *dst, const char *src, uint8_t cap)
{
    uint8_t n = 0;
    for (; *src && n + 1 < cap; src++) if (u_digit(*src)) dst[n++] = *src;
    dst[n] = 0;
    return n;
}

void u_phone_id(char *dst, const char *src, uint8_t cap)
{
    char d[20]; uint8_t n = u_digits_only(d, src, sizeof d);
    if (n == 10 && cap > 12) { dst[0] = '9'; dst[1] = '1'; u_copy(dst + 2, d, (uint16_t)(cap - 2)); }
    else u_copy(dst, d, cap);
}

int u_same_phone(const char *a, const char *b)
{
    char x[20], y[20];
    uint8_t na = u_digits_only(x, a, sizeof x), nb = u_digits_only(y, b, sizeof y);
    if (na < 10 || nb < 10) return 0;
    for (uint8_t i = 1; i <= 10; i++) if (x[na - i] != y[nb - i]) return 0;
    return 1;
}

#ifndef HOST_TEST   /* the PC test build uses the C library's versions */
void *memcpy(void *d, const void *s, size_t n)
{
    uint8_t *dd = d; const uint8_t *ss = s;
    while (n--) *dd++ = *ss++;
    return d;
}
void *memset(void *d, int c, size_t n)
{
    uint8_t *dd = d;
    while (n--) *dd++ = (uint8_t)c;
    return d;
}
int memcmp(const void *a, const void *b, size_t n)
{
    const uint8_t *x = a, *y = b;
    for (; n; n--, x++, y++) if (*x != *y) return *x - *y;
    return 0;
}
#endif
