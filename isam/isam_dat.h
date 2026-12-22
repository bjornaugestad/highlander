#ifndef ISAM_DAT_H
#define ISAM_DAT_H

#include "isam.h"
#include <sys/types.h>

#define ISAM_DAT_HEADER_LEN 128
#define ISAM_DAT_PREFIX_LEN 32768
#define ISAM_DAT_SLOT_DELETED 0
#define ISAM_DAT_SLOT_LIVE 1

/*
 * Encode the version 3 fixed-length header. The record length is
 * positive and destsize is at least ISAM_DAT_HEADER_LEN.
 * On failure, dest is unchanged.
 */
status_t isam_dat_header_encode(
    void *dest,
    size_t destsize,
    size_t record_len);

/*
 * Decode and validate a header from untrusted bytes. On failure,
 * out_record_len is unchanged. Bytes after the header are ignored.
 */
status_t isam_dat_header_decode(
    const void *src,
    size_t srclen,
    size_t *out_record_len);

/* Compute the state byte offset. The caller checks the slot count. */
status_t isam_dat_slot_offset(uint64_t id, size_t record_len, off_t *out_offset);

/* Validate geometry and return the number of complete slots. */
status_t isam_dat_slot_count(
    off_t size,
    size_t record_len,
    uint64_t *out_nslots);

struct isam_io_ops;

/* Check a reserved range or a deleted payload within validated bounds. */
status_t isam_dat_check_zero(const struct isam_io_ops *ops, int fd,
    off_t offset, size_t remaining);

/* Write occupied slots in a newly created data file. */
status_t isam_dat_write_definitions(const struct isam_io_ops *ops, int fd,
    const struct isam_schema *schema);

/* Read and validate the prefix and geometry of an open data file.
 * The caller owns the returned schema. Failure leaves outputs unchanged.
 */
status_t isam_dat_read_metadata(
    const struct isam_io_ops *ops,
    int fd,
    struct isam_schema **out_schema,
    uint64_t *out_nslots);

#endif
