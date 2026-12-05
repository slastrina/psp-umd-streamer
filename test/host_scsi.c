/* Host unit tests for msc_scsi (the USB mass-storage command layer). */
#include "../umdusb/msc_scsi.h"
#include <stdio.h>
#include <string.h>

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); g_fail = 1; } } while (0)

static msc_state_t S;
static msc_result_t R;

static void cmd(const uint8_t *cdb, int len, uint32_t xfer)
{
    msc_command(&S, cdb, len, xfer, 1, &R);
}

static void sense(uint8_t *key, uint8_t *asc)
{
    static const uint8_t rs[6] = { 0x03, 0, 0, 0, 18, 0 };
    cmd(rs, 6, 18);
    *key = R.buf[2] & 0x0F;
    *asc = R.buf[12];
}

int main(void)
{
    uint8_t key, asc;
    static const uint8_t tur[6] = { 0x00 };
    static const uint8_t inq[6] = { 0x12, 0, 0, 0, 36, 0 };
    static const uint8_t rcap[10] = { 0x25 };
    static const uint8_t ms6[6] = { 0x1A, 0, 0x3F, 0, 192, 0 };
    static const uint8_t rfc[10] = { 0x23, 0, 0, 0, 0, 0, 0, 0, 252, 0 };

    msc_init(&S, "SONY", "PSP UMD Bridge", "0.6");

    /* No medium */
    cmd(tur, 6, 0);
    CHECK(R.failed);
    sense(&key, &asc);
    CHECK(key == SK_NOT_READY && asc == 0x3A);
    cmd(rfc, 10, 252);
    CHECK(!R.failed && R.len == 12 && R.buf[8] == 0x03);

    /* INQUIRY works without a medium */
    cmd(inq, 6, 36);
    CHECK(!R.failed && R.data == MSC_BUF && R.len == 36);
    CHECK(R.buf[0] == 0x00 && R.buf[1] == 0x80);
    CHECK(!memcmp(R.buf + 8, "SONY    ", 8) && !memcmp(R.buf + 16, "PSP UMD Bridge  ", 16));
    cmd(inq, 6, 5);                                   /* host asks for less */
    CHECK(R.len == 5);

    /* Insert a read-only medium: first access reports UNIT ATTENTION */
    msc_medium_t m = { .blocks = 1000, .writable = 0 };
    msc_set_medium(&S, &m);
    cmd(tur, 6, 0);
    CHECK(R.failed);
    sense(&key, &asc);
    CHECK(key == SK_UNIT_ATTENTION && asc == 0x28);
    cmd(tur, 6, 0);
    CHECK(!R.failed);

    /* Capacity */
    cmd(rcap, 10, 8);
    CHECK(!R.failed && R.len == 8);
    CHECK(R.buf[0] == 0 && R.buf[1] == 0 && R.buf[2] == 0x03 && R.buf[3] == 0xE7);   /* 999 */
    CHECK(R.buf[6] == 0x02 && R.buf[7] == 0x00);                                      /* 512 */
    cmd(rfc, 10, 252);
    CHECK(R.buf[8] == 0x02 && R.buf[7] == 0xE8 && R.buf[6] == 0x03 && R.buf[10] == 0x02);

    /* Write-protect bit */
    cmd(ms6, 6, 192);
    CHECK(!R.failed && (R.buf[2] & 0x80));

    /* READ(10) lba 10, 4 blocks */
    uint8_t rd10[10] = { 0x28, 0, 0, 0, 0, 10, 0, 0, 4, 0 };
    cmd(rd10, 10, 4 * 512);
    CHECK(!R.failed && R.data == MSC_READ && R.lba == 10 && R.count == 4);
    /* past the end */
    uint8_t rd_end[10] = { 0x28, 0, 0, 0, 0x03, 0xE6, 0, 0, 4, 0 };   /* lba 998 + 4 */
    cmd(rd_end, 10, 4 * 512);
    CHECK(R.failed);
    sense(&key, &asc);
    CHECK(key == SK_ILLEGAL_REQUEST && asc == 0x21);
    /* READ(6) with count 0 means 256 */
    uint8_t rd6[6] = { 0x08, 0, 0, 0, 0, 0 };
    cmd(rd6, 6, 256 * 512);
    CHECK(R.data == MSC_READ && R.count == 256);

    /* WRITE on a read-only medium */
    uint8_t wr10[10] = { 0x2A, 0, 0, 0, 0, 1, 0, 0, 1, 0 };
    cmd(wr10, 10, 512);
    CHECK(R.failed);
    sense(&key, &asc);
    CHECK(key == SK_DATA_PROTECT && asc == 0x27);

    /* Writable medium (flash update mode) */
    msc_medium_t w = { .blocks = 2048, .writable = 1 };
    msc_set_medium(&S, &w);
    cmd(tur, 6, 0);                                   /* consume UNIT ATTENTION */
    sense(&key, &asc);
    cmd(wr10, 10, 512);
    CHECK(!R.failed && R.data == MSC_WRITE && R.lba == 1 && R.count == 1);
    cmd(ms6, 6, 192);
    CHECK(!(R.buf[2] & 0x80));

    /* Medium removed: host learns about it on its next access */
    msc_set_medium(&S, NULL);
    CHECK(!S.absent_reported);
    cmd(tur, 6, 0);
    CHECK(R.failed && S.absent_reported);
    cmd(rd10, 10, 2048);
    CHECK(R.failed && R.data == MSC_NONE);
    sense(&key, &asc);
    CHECK(key == SK_NOT_READY && asc == 0x3A);

    /* PREVENT MEDIUM REMOVAL is refused (keeps hosts polling); ALLOW is fine */
    static const uint8_t prevent[6] = { 0x1E, 0, 0, 0, 1, 0 };
    static const uint8_t allow[6] = { 0x1E, 0, 0, 0, 0, 0 };
    cmd(prevent, 6, 0);
    CHECK(R.failed);
    sense(&key, &asc);
    CHECK(key == SK_ILLEGAL_REQUEST && asc == 0x24);
    cmd(allow, 6, 0);
    CHECK(!R.failed);

    /* Unknown opcode */
    static const uint8_t bad[6] = { 0xC7 };
    cmd(bad, 6, 0);
    CHECK(R.failed);
    sense(&key, &asc);
    CHECK(key == SK_ILLEGAL_REQUEST && asc == 0x20);

    printf(g_fail ? "SCSI TESTS FAILED\n" : "SCSI tests passed\n");
    return g_fail;
}
