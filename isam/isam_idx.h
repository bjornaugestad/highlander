#ifndef ISAM_IDX_H
#define ISAM_IDX_H

#include "isam.h"

#define ISAM_IDX_PAGE_SIZE 4096

/* In-memory dictionary values, not a disk representation. */
struct isam_idx_header {
    size_t record_len;
    uint64_t free_record_head;
    uint64_t free_page_head;
};

/*
 * Encode a version 1 dictionary page. destsize must be at least
 * ISAM_IDX_PAGE_SIZE. Header must have positive record_len and distinct
 * heads if both are nonzero. Source and destination must not overlap.
 * On failure, dest is unchanged.
 */
status_t isam_idx_header_encode(
    void *dest,
    size_t destsize,
    const struct isam_idx_header *header);

/*
 * Decode a dictionary from untrusted bytes. On failure, out_header
 * is unchanged. Source and output must not overlap. Bytes after the
 * dictionary page are ignored.
 * File geometry and referenced page contents are validated separately.
 */
status_t isam_idx_header_decode(
    const void *src,
    size_t srclen,
    struct isam_idx_header *out_header);

#endif
