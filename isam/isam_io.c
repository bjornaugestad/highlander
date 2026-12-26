#include "isam_io.h"
#include <assert.h>
#include <limits.h>

_Static_assert(CHAR_BIT == 8, "ISAM requires eight-bit bytes");
_Static_assert(sizeof(off_t) >= 8, "ISAM requires large file support");

static _Thread_local struct isam_error pending_error;
static _Thread_local int index_fd = -1;
static _Thread_local bool write_attempted;

const struct isam_error *isam_io_pending(void)
{
    return pending_error.operation == ISAM_IO_NONE ? NULL : &pending_error;
}

void isam_error_begin(int idx_fd)
{
    assert(idx_fd >= -1);

    pending_error.operation = ISAM_IO_NONE;
    index_fd = idx_fd;
    write_attempted = false;
}

bool isam_io_write_attempted(void)
{
    return write_attempted;
}

status_t isam_io_failure(enum isam_io_operation operation,
    enum isam_component component)
{
    assert(operation >= ISAM_IO_OPEN && operation <= ISAM_IO_CLOSE);
    assert(operation != ISAM_IO_READ && operation != ISAM_IO_WRITE);
    assert(component >= ISAM_COMPONENT_DIR && component <= ISAM_COMPONENT_IDX);

    pending_error = (struct isam_error){ 0, operation, component, -1 };
    return failure;
}

static status_t descriptor_failure(enum isam_io_operation operation,
    int fd, off_t offset)
{
    assert(fd >= 0);
    assert(operation == ISAM_IO_READ || operation == ISAM_IO_WRITE ||
        operation == ISAM_IO_SIZE || operation == ISAM_IO_SYNC);
    assert(offset >= -1);
    assert((offset >= 0) == (operation == ISAM_IO_READ || operation == ISAM_IO_WRITE));

    enum isam_component component = fd == index_fd
        ? ISAM_COMPONENT_IDX : ISAM_COMPONENT_DAT;
    pending_error = (struct isam_error){ 0, operation, component, offset };
    return failure;
}

status_t isam_io_open(
    const struct isam_io_ops *p,
    const char *path,
    enum isam_io_open_mode mode,
    int *out_fd)
{
    assert(p != NULL);
    assert(p->open != NULL);
    assert(path != NULL);
    assert(*path != '\0');
    assert(mode == ISAM_IO_OPEN_EXISTING || mode == ISAM_IO_CREATE_NEW ||
        mode == ISAM_IO_OPEN_READONLY);
    assert(out_fd != NULL);

    int fd = -1;
    if (!p->open(p->context, path, mode, &fd))
        return failure;

    assert(fd >= 0);

    *out_fd = fd;
    return success;
}

status_t isam_io_close(const struct isam_io_ops *p, int fd)
{
    assert(p != NULL);
    assert(p->close != NULL);
    assert(fd >= 0);

    return p->close(p->context, fd);
}

status_t isam_io_unlink(const struct isam_io_ops *p, const char *path)
{
    assert(p != NULL);
    assert(p->unlink != NULL);
    assert(path != NULL);
    assert(*path != '\0');

    return p->unlink(p->context, path);
}

status_t isam_io_read_at(
    const struct isam_io_ops *p,
    int fd,
    off_t offset,
    void *dest,
    size_t destsize,
    size_t *out_nread)
{
    assert(p != NULL);
    assert(p->read_at != NULL);
    assert(fd >= 0);
    assert(offset >= 0);
    assert(dest != NULL);
    assert(destsize > 0);
    assert(destsize <= (size_t)SSIZE_MAX);
    assert(out_nread != NULL);

    size_t nread = 0;
    if (!p->read_at(p->context, fd, offset, dest, destsize, &nread))
        return failure;

    assert(nread <= destsize);

    *out_nread = nread;
    return success;
}

status_t isam_io_write_at(
    const struct isam_io_ops *p,
    int fd,
    off_t offset,
    const void *src,
    size_t srclen,
    size_t *out_nwritten)
{
    assert(p != NULL);
    assert(p->write_at != NULL);
    assert(fd >= 0);
    assert(offset >= 0);
    assert(src != NULL);
    assert(srclen > 0);
    assert(srclen <= (size_t)SSIZE_MAX);
    assert(out_nwritten != NULL);

    size_t nwritten = 0;
    write_attempted = true;
    if (!p->write_at(p->context, fd, offset, src, srclen, &nwritten))
        return failure;

    assert(nwritten <= srclen);

    *out_nwritten = nwritten;
    return success;
}

status_t isam_io_get_size(
    const struct isam_io_ops *p,
    int fd,
    off_t *out_size)
{
    assert(p != NULL);
    assert(p->get_size != NULL);
    assert(fd >= 0);
    assert(out_size != NULL);

    off_t size = 0;
    if (!p->get_size(p->context, fd, &size))
        return descriptor_failure(ISAM_IO_SIZE, fd, -1);

    assert(size >= 0);

    *out_size = size;
    return success;
}

status_t isam_io_sync(const struct isam_io_ops *p, int fd)
{
    assert(p != NULL);
    assert(p->sync != NULL);
    assert(fd >= 0);

    if (!p->sync(p->context, fd))
        return descriptor_failure(ISAM_IO_SYNC, fd, -1);

    return success;
}

status_t isam_io_read_exact(
    const struct isam_io_ops *p,
    int fd,
    off_t offset,
    void *dest,
    size_t destsize)
{
    assert(p != NULL);
    assert(p->read_at != NULL);
    assert(fd >= 0);
    assert(offset >= 0);
    assert(dest != NULL);
    assert(destsize > 0 && destsize <= (size_t)SSIZE_MAX);

    off_t end;
    if (__builtin_add_overflow(offset, destsize, &end))
        return fail(EOVERFLOW);

    unsigned char *buf = dest;
    while (destsize > 0) {
        size_t nread;
        if (!isam_io_read_at(p, fd, offset, buf, destsize, &nread)) {
            if (errno == EINTR)
                continue;

            return descriptor_failure(ISAM_IO_READ, fd, offset);
        }

        if (nread == 0) {
            errno = EIO;
            return descriptor_failure(ISAM_IO_READ, fd, offset);
        }

        buf += nread;
        offset += (off_t)nread;
        destsize -= nread;
    }

    assert(offset == end);

    return success;
}

status_t isam_io_write_exact(
    const struct isam_io_ops *p,
    int fd,
    off_t offset,
    const void *src,
    size_t srclen)
{
    assert(p != NULL);
    assert(p->write_at != NULL);
    assert(fd >= 0);
    assert(offset >= 0);
    assert(src != NULL);
    assert(srclen > 0 && srclen <= (size_t)SSIZE_MAX);

    off_t end;
    if (__builtin_add_overflow(offset, srclen, &end))
        return fail(EOVERFLOW);

    const unsigned char *buf = src;
    while (srclen > 0) {
        size_t nwritten;
        if (!isam_io_write_at(p, fd, offset, buf, srclen, &nwritten)) {
            if (errno == EINTR)
                continue;

            return descriptor_failure(ISAM_IO_WRITE, fd, offset);
        }

        if (nwritten == 0) {
            errno = EIO;
            return descriptor_failure(ISAM_IO_WRITE, fd, offset);
        }

        buf += nwritten;
        offset += (off_t)nwritten;
        srclen -= nwritten;
    }

    assert(offset == end);

    return success;
}
