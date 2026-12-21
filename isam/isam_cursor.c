#include "isam.h"
#include <errno.h>

status_t isam_cursor_open(
    struct isam_file *file,
    uint32_t index_id,
    uint32_t order,
    struct isam_cursor **out_cursor)
{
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
    (void)cursor;
    (void)key;
    (void)keylen;
    (void)seek;
    return fail(ENOSYS);
}

status_t isam_cursor_first(struct isam_cursor *cursor)
{
    (void)cursor;
    return fail(ENOSYS);
}

status_t isam_cursor_next(struct isam_cursor *cursor)
{
    (void)cursor;
    return fail(ENOSYS);
}

status_t isam_cursor_prev(struct isam_cursor *cursor)
{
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
    (void)cursor;
    (void)out_record_id;
    (void)dest;
    (void)destsize;
    (void)out_record_len;
    return fail(ENOSYS);
}

status_t isam_cursor_close(struct isam_cursor *cursor)
{
    (void)cursor;
    return fail(ENOSYS);
}
