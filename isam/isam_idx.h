#ifndef ISAM_IDX_H
#define ISAM_IDX_H

#include "isam_io.h"

#define ISAM_IDX_PAGE_SIZE 4096

enum {
    ISAM_RECORD_TOP = 1,
    ISAM_PAGE_TOP = 2,
    ISAM_FIRST_DYNAMIC = 3
};

enum { ISAM_LIST = 1, ISAM_LISTED = 2, ISAM_RECORDS = 3 };

/* In-memory dictionary values, not a disk representation. */
struct isam_idx_header {
    size_t record_len;
    uint64_t roots[ISAM_MAX_INDEXES];
};

/*
 * Encode a version 3 dictionary page. destsize must be at least
 * ISAM_IDX_PAGE_SIZE. Positive record length, distinct dynamic roots.
 * Source and destination must not overlap.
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

/* Create a dictionary and both stack tops. On failure after creation,
 * attempt to remove the new file and preserve the original error.
 */
/* Build retains the descriptor. Create closes it. */
status_t isam_idx_build(const struct isam_io_ops *ops, const char *path,
    size_t record_len, int *out_fd);
status_t isam_idx_create(
    const struct isam_io_ops *ops,
    const char *path,
    size_t record_len);

/* Check geometry without fetching a dictionary for each record ID. */
status_t isam_idx_page_count(const struct isam_io_ops *ops, int fd,
    uint64_t *out_npages);

/* Read the dictionary and validate file geometry and page references.
 * npages includes the dictionary. Both outputs are unchanged on failure.
 */
status_t isam_idx_read_metadata(
    const struct isam_io_ops *ops,
    int fd,
    struct isam_idx_header *out_header,
    uint64_t *out_npages);

/* Open and validate an existing index file, read-only or read/write.
 * On success the caller owns fd and closes it with isam_io_close().
 * On failure all outputs are unchanged.
 */
status_t isam_idx_open(
    const struct isam_io_ops *ops,
    const char *path,
    enum isam_io_open_mode mode,
    int *out_fd,
    struct isam_idx_header *out_header,
    uint64_t *out_npages);

/* Exclusive access. Publish an initialized, owned tree for a defined
 * index or zero to detach it. Preserve the other roots.
 */
status_t isam_idx_set_root(const struct isam_io_ops *ops, int fd,
    uint32_t index_id, uint64_t root);

/* Exclusive access required. Return a zeroed page, reusing free
 * pages first. Leave out_id unchanged on failure. After a failed
 * write the file may require repair before further use.
 */
status_t isam_idx_page_alloc(
    const struct isam_io_ops *ops, int fd, uint64_t *out_id);

/* Release a detached, owned page. Page zero is the dictionary. */
status_t isam_idx_page_release(
    const struct isam_io_ops *ops, int fd, uint64_t id);

/* Exclusive access required. Push a newly deleted record once.
 * nslots is the current number of physical slots in the data file.
 * Pop returns zero on an empty stack. On failure leave out_id
 * unchanged. Failed mutations may require repair before reuse.
 */
status_t isam_idx_record_push(const struct isam_io_ops *ops, int fd,
    uint64_t nslots, uint64_t id);
/* Inspect the next candidate without modifying either file. */
status_t isam_idx_record_peek(const struct isam_io_ops *ops, int fd,
    uint64_t nslots, uint64_t *out_id);
status_t isam_idx_record_pop(const struct isam_io_ops *ops, int fd,
    uint64_t nslots, uint64_t *out_id);

#endif
