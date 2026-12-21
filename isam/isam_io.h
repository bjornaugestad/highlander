#ifndef ISAM_IO_H
#define ISAM_IO_H

#include "isam.h"

/*
 * Low-level positional byte I/O. file_id identifies an open file in
 * the backend context. The table and context are borrowed by callers.
 * A NULL context is permitted for stateless backends.
 *
 * Each callback attempts one transfer of a nonzero length. On success
 * it reports the actual number of bytes transferred (possibly zero).
 * On failure it sets errno; the callback's count is unspecified.
 * A failed write need not be reversible.
 * No retry, buffering, locking or transaction policy belongs here.
 */
struct isam_io_ops {
    void *context;
    status_t (*read_at)(
        void *context,
        uint64_t file_id,
        uint64_t offset,
        void *dest,
        size_t destsize,
        size_t *out_nread);
    status_t (*write_at)(
        void *context,
        uint64_t file_id,
        uint64_t offset,
        const void *src,
        size_t srclen,
        size_t *out_nwritten);
};

/* Transfer counts are left unchanged on failure. */
status_t isam_io_read_at(
    const struct isam_io_ops *p,
    uint64_t file_id,
    uint64_t offset,
    void *dest,
    size_t destsize,
    size_t *out_nread);

status_t isam_io_write_at(
    const struct isam_io_ops *p,
    uint64_t file_id,
    uint64_t offset,
    const void *src,
    size_t srclen,
    size_t *out_nwritten);

#endif
