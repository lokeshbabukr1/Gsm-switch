#include "store.h"
#include "hal.h"
#include "util.h"
#include "config.h"

rec_t g_rec __attribute__((aligned(4)));
static uint8_t cur_page = STORE_PAGES - 1;   /* page holding g_rec; first save goes to page 0 */

static uint16_t crc16(const uint8_t *p, uint16_t n)
{
    uint16_t c = 0xFFFF;
    while (n--) {
        c ^= (uint16_t)(*p++) << 8;
        for (uint8_t i = 0; i < 8; i++) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
    }
    return c;
}

static int rec_valid(const rec_t *r)
{
    return r->magic == REC_MAGIC && r->crc == crc16((const uint8_t *)r, sizeof(rec_t) - 2);
}

void store_load(void)
{
    int best = -1; uint16_t bseq = 0;
    for (uint8_t i = 0; i < STORE_PAGES; i++) {
        const rec_t *r = (const rec_t *)hal_store_page(i);
        if (!rec_valid(r)) continue;
        if (best < 0 || (int16_t)(r->seq - bseq) > 0) { best = i; bseq = r->seq; }
    }
    if (best >= 0) {
        memcpy(&g_rec, hal_store_page((uint8_t)best), sizeof g_rec);
        cur_page = (uint8_t)best;
        return;
    }
    memset(&g_rec, 0, sizeof g_rec);
    g_rec.magic = REC_MAGIC;
    g_rec.flags = RESTORE_DEFAULT ? FLAG_RESTORE : 0;
    u_copy(g_rec.pin, DEFAULT_PIN, sizeof g_rec.pin);
    u_copy(g_rec.id, DEVICE_ID, sizeof g_rec.id);
}

int store_save(void)
{
    g_rec.magic = REC_MAGIC;
    g_rec.seq++;
    g_rec.crc = crc16((const uint8_t *)&g_rec, sizeof(rec_t) - 2);
    uint8_t next = (uint8_t)((cur_page + 1) % STORE_PAGES);
    int bad = hal_store_write(next, (const uint8_t *)&g_rec) ||
              !rec_valid((const rec_t *)hal_store_page(next));          /* read-back check */
    cur_page = next;      /* a worn page is skipped next time; older records stay valid */
    return bad ? -1 : 0;
}
