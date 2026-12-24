#include "isam_io.h"
#include "isam_env_internal.h"
#include <sys/file.h>
#include <assert.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>

status_t isam_lock_fd(int fd, bool readonly)
{
    assert(fd >= 0);

    int mode = readonly ? LOCK_SH : LOCK_EX;
    if (flock(fd, mode | LOCK_NB) == -1)
        return errno == EWOULDBLOCK ? fail(EBUSY) : failure;

    return success;
}

/* A duplicate keeps the first open description locked even if its
 * original worker closes before the other handles in this pair. */
static int posix_pin(void *context, int fd, bool readonly)
{
    assert(fd >= 0);

    (void)context;
    int guard = fcntl(fd, F_DUPFD_CLOEXEC, 0);
    if (guard == -1)
        return -1;

    if (!isam_lock_fd(guard, readonly)) {
        int cause = errno;
        (void)close(guard);
        errno = cause;
        return -1;
    }

    return guard;
}

static status_t posix_open(
    void *context,
    const char *path,
    enum isam_io_open_mode mode,
    int *out_fd)
{
    assert(path != NULL);
    assert(*path != '\0');
    assert(mode == ISAM_IO_OPEN_EXISTING || mode == ISAM_IO_CREATE_NEW ||
        mode == ISAM_IO_OPEN_READONLY);
    assert(out_fd != NULL);

    (void)context;
    int flags = O_CLOEXEC;
    if (mode == ISAM_IO_OPEN_READONLY)
        flags |= O_RDONLY | O_NONBLOCK;
    else
        flags |= O_RDWR;

    if (mode == ISAM_IO_CREATE_NEW)
        flags |= O_CREAT | O_EXCL;

    int fd = open(path, flags, 0600);
    if (fd == -1)
        return failure;

    if (mode == ISAM_IO_OPEN_READONLY) {
        struct stat st;
        if (fstat(fd, &st) == -1) {
            int cause = errno;
            (void)close(fd);
            return fail(cause);
        }

        if (!S_ISREG(st.st_mode)) {
            (void)close(fd);
            return fail(EINVAL);
        }
    }

    *out_fd = fd;
    return success;
}

static status_t posix_close(void *context, int fd)
{
    assert(fd >= 0);

    (void)context;
    if (close(fd) == -1)
        return failure;

    return success;
}

static status_t posix_unlink(void *context, const char *path)
{
    assert(path != NULL);
    assert(*path != '\0');

    (void)context;
    if (unlink(path) == -1)
        return failure;

    return success;
}

static status_t posix_read_at(
    void *context,
    int fd,
    off_t offset,
    void *dest,
    size_t destsize,
    size_t *out_nread)
{
    assert(fd >= 0);
    assert(offset >= 0);
    assert(dest != NULL);
    assert(destsize > 0 && destsize <= (size_t)SSIZE_MAX);
    assert(out_nread != NULL);

    (void)context;
    ssize_t nread = pread(fd, dest, destsize, offset);
    if (nread == -1)
        return failure;

    *out_nread = (size_t)nread;
    return success;
}

static status_t posix_write_at(
    void *context,
    int fd,
    off_t offset,
    const void *src,
    size_t srclen,
    size_t *out_nwritten)
{
    assert(fd >= 0);
    assert(offset >= 0);
    assert(src != NULL);
    assert(srclen > 0 && srclen <= (size_t)SSIZE_MAX);
    assert(out_nwritten != NULL);

    (void)context;
    ssize_t nwritten = pwrite(fd, src, srclen, offset);
    if (nwritten == -1)
        return failure;

    *out_nwritten = (size_t)nwritten;
    return success;
}

static status_t posix_identify(void *context, int fd,
    struct isam_io_identity *out)
{
    assert(fd >= 0);
    assert(out != NULL);

    (void)context;
    struct stat st;
    if (fstat(fd, &st) == -1)
        return failure;

    out->device = st.st_dev;
    out->inode = st.st_ino;
    return success;
}

static status_t posix_get_size(
    void *context,
    int fd,
    off_t *out_size)
{
    assert(fd >= 0);
    assert(out_size != NULL);

    (void)context;
    struct stat st;
    if (fstat(fd, &st) == -1)
        return failure;

    if (st.st_size < 0)
        return fail(EIO);

    *out_size = st.st_size;
    return success;
}

static status_t posix_sync(void *context, int fd)
{
    assert(fd >= 0);

    (void)context;
    if (fsync(fd) == -1)
        return failure;

    return success;
}

const struct isam_io_ops *isam_io_posix_ops(void)
{
    static const struct isam_io_ops ops = {
        .open = posix_open,
        .close = posix_close,
        .unlink = posix_unlink,
        .read_at = posix_read_at,
        .write_at = posix_write_at,
        .identify = posix_identify,
        .pin = posix_pin,
        .unpin = posix_close,
        .get_size = posix_get_size,
        .sync = posix_sync
    };
    return &ops;
}
