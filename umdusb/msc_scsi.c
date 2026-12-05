/* msc_scsi: see msc_scsi.h */
#include "msc_scsi.h"
#include <string.h>

static void be16(uint8_t *p, uint32_t v) { p[0] = v >> 8; p[1] = v; }
static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static uint32_t rbe16(const uint8_t *p) { return (p[0] << 8) | p[1]; }
static uint32_t rbe32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

static void pad(char *dst, const char *src, int n)
{
    int i = 0;
    for (; i < n && src[i]; i++) dst[i] = src[i];
    for (; i < n; i++) dst[i] = ' ';
}

void msc_init(msc_state_t *s, const char *vendor, const char *product, const char *revision)
{
    memset(s, 0, sizeof(*s));
    pad(s->vendor, vendor, 8);
    pad(s->product, product, 16);
    pad(s->revision, revision, 4);
}

void msc_set_medium(msc_state_t *s, const msc_medium_t *m)
{
    if (m) {
        s->medium = *m;
        s->present = 1;
    } else {
        memset(&s->medium, 0, sizeof(s->medium));
        s->present = 0;
    }
    s->absent_reported = 0;
    s->unit_attention = 1;
}

void msc_fail(msc_state_t *s, msc_result_t *r, uint8_t key, uint8_t asc, uint8_t ascq)
{
    s->sense_key = key;
    s->asc = asc;
    s->ascq = ascq;
    r->failed = 1;
}

static void ok(msc_state_t *s, msc_result_t *r)
{
    (void)r;
    s->sense_key = s->asc = s->ascq = 0;
}

static void reply(msc_result_t *r, uint32_t len, uint32_t xfer_len)
{
    r->data = MSC_BUF;
    r->len = len < xfer_len ? len : xfer_len;
}

/* Commands that need a medium; also delivers a pending UNIT ATTENTION. */
static int need_medium(msc_state_t *s, msc_result_t *r)
{
    if (!s->present) {
        msc_fail(s, r, SK_NOT_READY, 0x3A, 0x00);        /* medium not present */
        s->absent_reported = 1;
        return 0;
    }
    if (s->unit_attention) {
        s->unit_attention = 0;
        msc_fail(s, r, SK_UNIT_ATTENTION, 0x28, 0x00);   /* medium may have changed */
        return 0;
    }
    return 1;
}

static void block_op(msc_state_t *s, msc_result_t *r, int write, uint32_t lba, uint32_t count)
{
    if (!need_medium(s, r))
        return;
    if (count == 0) {
        ok(s, r);
        return;
    }
    if (lba >= s->medium.blocks || count > s->medium.blocks - lba) {
        msc_fail(s, r, SK_ILLEGAL_REQUEST, 0x21, 0x00);  /* LBA out of range */
        return;
    }
    if (write && !s->medium.writable) {
        msc_fail(s, r, SK_DATA_PROTECT, 0x27, 0x00);     /* write protected */
        return;
    }
    r->data = write ? MSC_WRITE : MSC_READ;
    r->lba = lba;
    r->count = count;
    ok(s, r);
}

void msc_command(msc_state_t *s, const uint8_t *cdb, int cdb_len,
                 uint32_t xfer_len, int dir_in, msc_result_t *r)
{
    (void)dir_in;
    memset(r, 0, sizeof(*r));
    if (cdb_len < 1) {
        msc_fail(s, r, SK_ILLEGAL_REQUEST, 0x20, 0x00);
        return;
    }
    uint8_t *b = r->buf;

    switch (cdb[0]) {
    case 0x00:                                           /* TEST UNIT READY */
        if (need_medium(s, r))
            ok(s, r);
        break;

    case 0x03:                                           /* REQUEST SENSE */
        b[0] = 0x70;                                     /* current, fixed format */
        b[2] = s->sense_key;
        b[7] = 10;                                       /* additional length */
        b[12] = s->asc;
        b[13] = s->ascq;
        reply(r, 18, xfer_len);
        s->sense_key = s->asc = s->ascq = 0;
        break;

    case 0x12:                                           /* INQUIRY */
        if (cdb_len >= 2 && (cdb[1] & 1)) {              /* EVPD: only page 0 */
            if (cdb[2] != 0) {
                msc_fail(s, r, SK_ILLEGAL_REQUEST, 0x24, 0x00);
                break;
            }
            b[1] = 0x00; b[3] = 1; b[4] = 0x00;          /* supported pages: 00 */
            reply(r, 5, xfer_len);
            ok(s, r);
            break;
        }
        b[0] = 0x00;                                     /* direct-access block device */
        b[1] = 0x80;                                     /* removable */
        b[2] = 0x04;                                     /* SPC-2 */
        b[3] = 0x02;                                     /* response data format */
        b[4] = 31;                                       /* additional length */
        memcpy(b + 8, s->vendor, 8);
        memcpy(b + 16, s->product, 16);
        memcpy(b + 32, s->revision, 4);
        reply(r, 36, xfer_len);
        ok(s, r);
        break;

    case 0x1A:                                           /* MODE SENSE(6) */
        b[0] = 3;                                        /* mode data length */
        b[2] = (s->present && !s->medium.writable) ? 0x80 : 0x00;   /* WP */
        reply(r, 4, xfer_len);
        ok(s, r);
        break;

    case 0x5A:                                           /* MODE SENSE(10) */
        be16(b, 6);
        b[3] = (s->present && !s->medium.writable) ? 0x80 : 0x00;
        reply(r, 8, xfer_len);
        ok(s, r);
        break;

    case 0x1E:                                           /* PREVENT ALLOW MEDIUM REMOVAL */
        /* We can't lock the UMD door. Refusing "prevent" (as card readers
         * do) keeps hosts polling for removal; a host that thinks the medium
         * is locked (macOS) stops checking and keeps a stale volume mounted. */
        if (cdb_len >= 5 && (cdb[4] & 0x03))
            msc_fail(s, r, SK_ILLEGAL_REQUEST, 0x24, 0x00);   /* invalid field in CDB */
        else
            ok(s, r);
        break;

    case 0x1B:                                           /* START STOP UNIT */
    case 0x35:                                           /* SYNCHRONIZE CACHE(10) */
        ok(s, r);
        break;

    case 0x2F:                                           /* VERIFY(10) */
        if (need_medium(s, r))
            ok(s, r);
        break;

    case 0x23: {                                         /* READ FORMAT CAPACITIES */
        /* header (list length 8) + one current/maximum capacity descriptor */
        b[3] = 8;
        be32(b + 4, s->present ? s->medium.blocks : 0);
        b[8] = s->present ? 0x02 : 0x03;                 /* formatted / no medium */
        b[9] = (MSC_BLOCK >> 16) & 0xFF;                 /* 24-bit block length */
        b[10] = (MSC_BLOCK >> 8) & 0xFF;
        b[11] = MSC_BLOCK & 0xFF;
        reply(r, 12, xfer_len);
        ok(s, r);
        break;
    }

    case 0x25:                                           /* READ CAPACITY(10) */
        if (!need_medium(s, r))
            break;
        be32(b, s->medium.blocks - 1);
        be32(b + 4, MSC_BLOCK);
        reply(r, 8, xfer_len);
        ok(s, r);
        break;

    case 0x9E:                                           /* SERVICE ACTION IN(16) */
        if ((cdb[1] & 0x1F) != 0x10) {                   /* only READ CAPACITY(16) */
            msc_fail(s, r, SK_ILLEGAL_REQUEST, 0x20, 0x00);
            break;
        }
        if (!need_medium(s, r))
            break;
        be32(b + 4, s->medium.blocks - 1);               /* 64-bit LBA, high word 0 */
        be32(b + 8, MSC_BLOCK);
        reply(r, 32, xfer_len);
        ok(s, r);
        break;

    case 0x08:                                           /* READ(6) */
    case 0x0A: {                                         /* WRITE(6) */
        uint32_t lba = ((cdb[1] & 0x1F) << 16) | (cdb[2] << 8) | cdb[3];
        uint32_t n = cdb[4] ? cdb[4] : 256;
        block_op(s, r, cdb[0] == 0x0A, lba, n);
        break;
    }
    case 0x28:                                           /* READ(10) */
    case 0x2A:                                           /* WRITE(10) */
        block_op(s, r, cdb[0] == 0x2A, rbe32(cdb + 2), rbe16(cdb + 7));
        break;
    case 0xA8:                                           /* READ(12) */
    case 0xAA:                                           /* WRITE(12) */
        block_op(s, r, cdb[0] == 0xAA, rbe32(cdb + 2), rbe32(cdb + 6));
        break;

    default:
        msc_fail(s, r, SK_ILLEGAL_REQUEST, 0x20, 0x00);  /* invalid opcode */
        break;
    }
}
