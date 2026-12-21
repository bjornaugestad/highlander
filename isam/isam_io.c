#include "isam_io.h"
#include <assert.h>

status_t isam_io_read_at(
    const struct isam_io_ops *p,
    uint64_t file_id,
    uint64_t offset,
    void *dest,
    size_t destsize,
    size_t *out_nread)
{
    assert(p != NULL);
    assert(p->read_at != NULL);
    assert(dest != NULL);
    assert(destsize > 0);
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
    uint64_t offset,
    const void *src,
    size_t srclen,
    size_t *out_nwritten)
{
    assert(p != NULL);
    assert(p->write_at != NULL);
    assert(src != NULL);
    assert(srclen > 0);
    assert(out_nwritten != NULL);

    size_t nwritten = 0;
    if (!p->write_at(p->context, file_id, offset, src, srclen, &nwritten))
        return failure;

    assert(nwritten <= srclen);

    *out_nwritten = nwritten;
    return success;
}
