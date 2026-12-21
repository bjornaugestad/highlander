#ifndef ISAM_IO_H
#define ISAM_IO_H

#include "isam.h"
#include <sys/types.h>

enum isam_io_open_mode {
    ISAM_IO_OPEN_EXISTING,
    ISAM_IO_CREATE_NEW
};

/*
 * Low-level positional byte I/O. file_id identifies an open file in
 * the backend context. The table and context are borrowed by callers.
 * A NULL context is permitted for stateless backends.
 * CREATE_NEW must not overwrite an existing file. OPEN_EXISTING
 * must not create or truncate a file. Close consumes the file ID;
 * callers must not retry close or reuse the ID after close fails.
 *
 * Each callback attempts one transfer of a nonzero length no greater
 * than SSIZE_MAX, at a nonnegative offset. On success
 * it reports the actual number of bytes transferred (possibly zero).
 * On failure it sets errno; the callback's count is unspecified.
 * A failed write need not be reversible.
 * No retry, buffering, locking or transaction policy belongs here.
 */
struct isam_io_ops {
    void *context;
    status_t (*open)(
        void *context,
        const char *path,
        enum isam_io_open_mode mode,
        uint64_t *out_file_id);
    status_t (*close)(void *context, uint64_t file_id);
    status_t (*read_at)(
        void *context,
        uint64_t file_id,
        off_t offset,
        void *dest,
        size_t destsize,
        size_t *out_nread);
    status_t (*write_at)(
        void *context,
        uint64_t file_id,
        off_t offset,
        const void *src,
        size_t srclen,
        size_t *out_nwritten);
    status_t (*get_size)(void *context, uint64_t file_id, off_t *out_size);
    status_t (*sync)(void *context, uint64_t file_id);
};

/* The file ID remains unchanged on open failure. */
status_t isam_io_open(
    const struct isam_io_ops *p,
    const char *path,
    enum isam_io_open_mode mode,
    uint64_t *out_file_id);

status_t isam_io_close(const struct isam_io_ops *p, uint64_t file_id);

/* Borrow the stateless POSIX backend. */
const struct isam_io_ops *isam_io_posix_ops(void);

/* Transfer counts are left unchanged on failure. */
status_t isam_io_read_at(
    const struct isam_io_ops *p,
    uint64_t file_id,
    off_t offset,
    void *dest,
    size_t destsize,
    size_t *out_nread);

status_t isam_io_write_at(
    const struct isam_io_ops *p,
    uint64_t file_id,
    off_t offset,
    const void *src,
    size_t srclen,
    size_t *out_nwritten);

/* Report the current file size; leave out_size unchanged on failure. */
status_t isam_io_get_size(
    const struct isam_io_ops *p,
    uint64_t file_id,
    off_t *out_size);

/* Request synchronization of an open file. */
status_t isam_io_sync(const struct isam_io_ops *p, uint64_t file_id);

#endif
