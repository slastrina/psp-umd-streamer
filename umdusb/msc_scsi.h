/*
 * msc_scsi: SCSI command set for a USB mass-storage (Bulk-Only) device.
 *
 * Hardware independent: the transport (psp_msc.c on the PSP, test code on
 * the host) hands each CBW's command block here and gets back what to do
 * for the data phase. Behaves like a card reader: "no medium" when nothing
 * is attached, "medium changed" (UNIT ATTENTION) after each change.
 */
#ifndef MSC_SCSI_H
#define MSC_SCSI_H

#include <stdint.h>

#define MSC_BLOCK 512u

typedef struct {
    uint32_t blocks;   /* capacity in 512-byte blocks */
    int      writable;
} msc_medium_t;

enum msc_data { MSC_NONE, MSC_BUF, MSC_READ, MSC_WRITE };

typedef struct {
    enum msc_data data;
    uint8_t  buf[64];           /* MSC_BUF: response bytes */
    uint32_t len;               /* MSC_BUF: bytes valid in buf */
    uint32_t lba, count;        /* MSC_READ/MSC_WRITE: blocks */
    int      failed;            /* CSW status 1 (sense is set) */
} msc_result_t;

typedef struct {
    msc_medium_t medium;
    int  present;
    int  unit_attention;        /* report "medium may have changed" once */
    int  absent_reported;       /* host has been told "no medium" since removal */
    uint8_t sense_key, asc, ascq;
    char vendor[8], product[16], revision[4];
} msc_state_t;

void msc_init(msc_state_t *s, const char *vendor, const char *product, const char *revision);

/* Attach or remove the medium (NULL = no medium). Raises UNIT ATTENTION. */
void msc_set_medium(msc_state_t *s, const msc_medium_t *m);

/* Process one command block. `xfer_len`/`dir_in` come from the CBW. */
void msc_command(msc_state_t *s, const uint8_t *cdb, int cdb_len,
                 uint32_t xfer_len, int dir_in, msc_result_t *r);

/* Set sense data after a failed block transfer (e.g. read error). */
void msc_fail(msc_state_t *s, msc_result_t *r, uint8_t key, uint8_t asc, uint8_t ascq);

/* Sense keys / codes used */
#define SK_NOT_READY        0x02
#define SK_MEDIUM_ERROR     0x03
#define SK_ILLEGAL_REQUEST  0x05
#define SK_UNIT_ATTENTION   0x06
#define SK_DATA_PROTECT     0x07

#endif
