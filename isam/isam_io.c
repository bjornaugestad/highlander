#include "isam_io.h"
#include <assert.h>
#include <limits.h>

_Static_assert(CHAR_BIT == 8, "ISAM requires eight-bit bytes");
_Static_assert(sizeof(off_t) >= 8, "ISAM requires large file support");

status_t isam_io_open(
    const struct isam_io_ops *p,
    const char *path,
    enum isam_io_open_mode mode,
    uint64_t *out_file_id)
{
    assert(p != NULL);
    assert(p->open != NULL);
    assert(path != NULL);
    assert(*path != '\0');
    assert(mode == ISAM_IO_OPEN_EXISTING || mode == ISAM_IO_CREATE_NEW);
    assert(out_file_id != NULL);

    uint64_t file_id = 0;
    if (!p->open(p->context, path, mode, &file_id))
        return failure;

    *out_file_id = file_id;
    return success;
}

status_t isam_io_close(const struct isam_io_ops *p, uint64_t file_id)
{
    assert(p != NULL);
    assert(p->close != NULL);

    return p->close(p->context, file_id);
}

status_t isam_io_read_at(
    const struct isam_io_ops *p,
    uint64_t file_id,
    off_t offset,
    void *dest,
    size_t destsize,
    size_t *out_nread)
{
    assert(p != NULL);
    assert(p->read_at != NULL);
    assert(offset >= 0);
    assert(dest != NULL);
    assert(destsize > 0);
    assert(destsize <= (size_t)SSIZE_MAX);
    assert(out_nread != NULL);

    size_t nread = 0;
    if (!p->read_at(p->context, file_id, offset, dest, destsize, &nread))
        return failure;

    assert(nread <= destsize);

    *out_nread = nread;
    return success;
}

status_t isam_io_write_at(
    const struct isam_io_ops *p,
    uint64_t file_id,
    off_t offset,
    const void *src,
    size_t srclen,
    size_t *out_nwritten)
{
    assert(p != NULL);
    assert(p->write_at != NULL);
    assert(offset >= 0);
    assert(src != NULL);
    assert(srclen > 0);
    assert(srclen <= (size_t)SSIZE_MAX);
    assert(out_nwritten != NULL);

    size_t nwritten = 0;
    if (!p->write_at(p->context, file_id, offset, src, srclen, &nwritten))
        return failure;

    assert(nwritten <= srclen);

    *out_nwritten = nwritten;
    return success;
}

status_t isam_io_get_size(
    const struct isam_io_ops *p,
    uint64_t file_id,
    off_t *out_size)
{
    assert(p != NULL);
    assert(p->get_size != NULL);
    assert(out_size != NULL);

    off_t size = 0;
    if (!p->get_size(p->context, file_id, &size))
        return failure;

    assert(size >= 0);

    *out_size = size;
    return success;
}

status_t isam_io_sync(const struct isam_io_ops *p, uint64_t file_id)
{
    assert(p != NULL);
    assert(p->sync != NULL);

    return p->sync(p->context, file_id);
}
