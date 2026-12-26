#ifndef ISAM_IO_H
#define ISAM_IO_H

#include "isam.h"
#include <sys/types.h>

/* Begin a fallible call. Transfers use the data file unless the
 * descriptor matches idx_fd. Pass -1 when no index is open.
 * Report only the primary failure, never a cleanup failure. */
void isam_error_begin(int idx_fd);
bool isam_io_write_attempted(void);
const struct isam_error *isam_io_pending(void);
status_t isam_io_failure(enum isam_io_operation operation,
    enum isam_component component);

/* Stable identity of an open component within a backend. Never persisted. */
struct isam_io_identity {
    dev_t device;
    ino_t inode;
};

enum isam_io_open_mode {
    ISAM_IO_OPEN_EXISTING,
    ISAM_IO_CREATE_NEW,
    ISAM_IO_OPEN_READONLY
};

/*
 * Low-level positional byte I/O. fd identifies an open file in
 * the backend context. The table and context are borrowed by callers.
 * A NULL context is permitted for stateless backends.
 * CREATE_NEW must not overwrite an existing file. OPEN_EXISTING
 * must not create or truncate a file. OPEN_READONLY opens an existing
 * file for reading only. A descriptor is nonnegative.
 * Close consumes it; callers must not retry close after failure.
 * Environment backends must identify open components consistently
 * across handles and aliases. Distinct files need distinct pairs.
 * Shared contexts must support concurrent callbacks on separate
 * handles. Do not reenter the library from a callback.
 *
 * Each callback attempts one transfer of a nonzero length no greater
 * than SSIZE_MAX, at a nonnegative offset. On success
 * it reports the actual number of bytes transferred (possibly zero).
 * On failure it sets errno; the callback's count is unspecified.
 * EINTR indicates that no bytes were transferred by that attempt.
 * A failed write need not be reversible.
 * No retry, buffering, locking or transaction policy belongs here.
 */
struct isam_io_ops {
    void *context;
    status_t (*open)(
        void *context,
        const char *path,
        enum isam_io_open_mode mode,
        int *out_fd);
    status_t (*close)(void *context, int fd);
    status_t (*unlink)(void *context, const char *path);
    status_t (*read_at)(
        void *context,
        int fd,
        off_t offset,
        void *dest,
        size_t destsize,
        size_t *out_nread);
    status_t (*write_at)(
        void *context,
        int fd,
        off_t offset,
        const void *src,
        size_t srclen,
        size_t *out_nwritten);
    status_t (*identify)(void *context, int fd, struct isam_io_identity *out);
    /* Nonblocking ownership primitives only. Called under the registry
     * mutex. Pin returns a separate guard lasting until unpin. */
    int (*pin)(void *context, int fd, bool readonly);
    status_t (*unpin)(void *context, int guard);
    status_t (*get_size)(void *context, int fd, off_t *out_size);
    status_t (*sync)(void *context, int fd);
};

/* The descriptor remains unchanged on open failure. */
status_t isam_io_open(
    const struct isam_io_ops *p,
    const char *path,
    enum isam_io_open_mode mode,
    int *out_fd);

status_t isam_io_close(const struct isam_io_ops *p, int fd);
status_t isam_io_unlink(const struct isam_io_ops *p, const char *path);

/* Borrow the stateless POSIX backend. */
const struct isam_io_ops *isam_io_posix_ops(void);

/* Transfer counts are left unchanged on failure. */
status_t isam_io_read_at(
    const struct isam_io_ops *p,
    int fd,
    off_t offset,
    void *dest,
    size_t destsize,
    size_t *out_nread);

status_t isam_io_write_at(
    const struct isam_io_ops *p,
    int fd,
    off_t offset,
    const void *src,
    size_t srclen,
    size_t *out_nwritten);

/* Report the current file size; leave out_size unchanged on failure. */
status_t isam_io_get_size(
    const struct isam_io_ops *p,
    int fd,
    off_t *out_size);

/* Request synchronization of an open file. */
status_t isam_io_sync(const struct isam_io_ops *p, int fd);

/*
 * Transfer exactly the requested nonzero number of bytes, at most
 * SSIZE_MAX. Retry EINTR and advance after short transfers.
 * Return EOVERFLOW if the end offset cannot be represented and EIO
 * on zero progress. Other errors propagate; partial transfers are
 * not rolled back.
 */
status_t isam_io_read_exact(
    const struct isam_io_ops *p,
    int fd,
    off_t offset,
    void *dest,
    size_t destsize);

status_t isam_io_write_exact(
    const struct isam_io_ops *p,
    int fd,
    off_t offset,
    const void *src,
    size_t srclen);

#endif
