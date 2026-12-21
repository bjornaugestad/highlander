#include "isam.h"
#include <assert.h>
#include <errno.h>

status_t isam_cursor_open(
    struct isam_file *file,
    uint32_t index_id,
    uint32_t order,
    struct isam_cursor **out_cursor)
{
    assert(file != NULL);
    assert(order == ISAM_CURSOR_ASCENDING ||
        order == ISAM_CURSOR_DESCENDING);
    assert(out_cursor != NULL);

    (void)file;
    (void)index_id;
    (void)order;
    (void)out_cursor;
    return fail(ENOSYS);
}

status_t isam_cursor_find(
    struct isam_cursor *cursor,
    const void *key,
    size_t keylen,
    enum isam_seek seek)
{
    assert(cursor != NULL);
    assert(key != NULL);
    assert(keylen > 0);
    assert(seek == ISAM_EQ || seek == ISAM_GT || seek == ISAM_GE ||
        seek == ISAM_LT || seek == ISAM_LE);

    (void)cursor;
    (void)key;
    (void)keylen;
    (void)seek;
    return fail(ENOSYS);
}

status_t isam_cursor_first(struct isam_cursor *cursor)
{
    assert(cursor != NULL);

    (void)cursor;
    return fail(ENOSYS);
}

status_t isam_cursor_next(struct isam_cursor *cursor)
{
    assert(cursor != NULL);

    (void)cursor;
    return fail(ENOSYS);
}

status_t isam_cursor_prev(struct isam_cursor *cursor)
{
    assert(cursor != NULL);

    (void)cursor;
    return fail(ENOSYS);
}

status_t isam_cursor_get(
    struct isam_cursor *cursor,
    uint64_t *out_record_id,
    void *dest,
    size_t destsize,
    size_t *out_record_len)
{
    assert(cursor != NULL);
    assert(out_record_id != NULL);
    assert(dest != NULL);
    assert(out_record_len != NULL);

    (void)cursor;
    (void)out_record_id;
    (void)dest;
    (void)destsize;
    (void)out_record_len;
    return fail(ENOSYS);
}

status_t isam_cursor_close(struct isam_cursor *cursor)
{
    assert(cursor != NULL);

    (void)cursor;
    return fail(ENOSYS);
}
