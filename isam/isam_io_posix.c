#include "isam_io.h"
#include <assert.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>

static status_t posix_open(
    void *context,
    const char *path,
    enum isam_io_open_mode mode,
    uint64_t *out_file_id)
{
    assert(path != NULL);
    assert(*path != '\0');
    assert(mode == ISAM_IO_OPEN_EXISTING || mode == ISAM_IO_CREATE_NEW);
    assert(out_file_id != NULL);

    (void)context;
    int flags = O_RDWR | O_CLOEXEC;
    if (mode == ISAM_IO_CREATE_NEW)
        flags |= O_CREAT | O_EXCL;

    int fd = open(path, flags, 0600);
    if (fd == -1)
        return failure;

    *out_file_id = (uint64_t)fd;
    return success;
}

static status_t posix_close(void *context, uint64_t file_id)
{
    assert(file_id <= INT_MAX);

    (void)context;
    if (close((int)file_id) == -1)
        return failure;

    return success;
}

static status_t posix_read_at(
    void *context,
    uint64_t file_id,
    off_t offset,
    void *dest,
    size_t destsize,
    size_t *out_nread)
{
    assert(file_id <= INT_MAX);
    assert(offset >= 0);
    assert(dest != NULL);
    assert(destsize > 0 && destsize <= (size_t)SSIZE_MAX);
    assert(out_nread != NULL);

    (void)context;
    ssize_t nread = pread((int)file_id, dest, destsize, offset);
    if (nread == -1)
        return failure;

    *out_nread = (size_t)nread;
    return success;
}

static status_t posix_write_at(
    void *context,
    uint64_t file_id,
    off_t offset,
    const void *src,
    size_t srclen,
    size_t *out_nwritten)
{
    assert(file_id <= INT_MAX);
    assert(offset >= 0);
    assert(src != NULL);
    assert(srclen > 0 && srclen <= (size_t)SSIZE_MAX);
    assert(out_nwritten != NULL);

    (void)context;
    ssize_t nwritten = pwrite((int)file_id, src, srclen, offset);
    if (nwritten == -1)
        return failure;

    *out_nwritten = (size_t)nwritten;
    return success;
}

static status_t posix_get_size(
    void *context,
    uint64_t file_id,
    off_t *out_size)
{
    assert(file_id <= INT_MAX);
    assert(out_size != NULL);

    (void)context;
    struct stat st;
    if (fstat((int)file_id, &st) == -1)
        return failure;

    if (st.st_size < 0)
        return fail(EIO);

    *out_size = st.st_size;
    return success;
}

static status_t posix_sync(void *context, uint64_t file_id)
{
    assert(file_id <= INT_MAX);

    (void)context;
    if (fsync((int)file_id) == -1)
        return failure;

    return success;
}

const struct isam_io_ops *isam_io_posix_ops(void)
{
    static const struct isam_io_ops ops = {
        .open = posix_open,
        .close = posix_close,
        .read_at = posix_read_at,
        .write_at = posix_write_at,
        .get_size = posix_get_size,
        .sync = posix_sync
    };
    return &ops;
}
