#include "isam.h"
#include <assert.h>
#include <errno.h>

status_t isam_record_insert(
    struct isam_file *p,
    const void *src,
    size_t srclen,
    uint64_t *out_record_id)
{
    assert(p != NULL);
    assert(src != NULL);
    assert(out_record_id != NULL);

    (void)p;
    (void)src;
    (void)srclen;
    (void)out_record_id;
    return fail(ENOSYS);
}

status_t isam_record_get(
    struct isam_file *p,
    uint64_t record_id,
    void *dest,
    size_t destsize,
    size_t *out_record_len)
{
    assert(p != NULL);
    assert(dest != NULL);
    assert(out_record_len != NULL);

    (void)p;
    (void)record_id;
    (void)dest;
    (void)destsize;
    (void)out_record_len;
    return fail(ENOSYS);
}

status_t isam_record_update(
    struct isam_file *p,
    uint64_t record_id,
    const void *src,
    size_t srclen)
{
    assert(p != NULL);
    assert(src != NULL);

    (void)p;
    (void)record_id;
    (void)src;
    (void)srclen;
    return fail(ENOSYS);
}

status_t isam_record_delete(
    struct isam_file *p,
    uint64_t record_id)
{
    assert(p != NULL);

    (void)p;
    (void)record_id;
    return fail(ENOSYS);
}
