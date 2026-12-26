#include "isam_handle_internal.h"
#include "isam.h"
#include "isam_dat.h"
#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include <stdbool.h>
#include <stdlib.h>

struct isam_cursor {
    struct isam_file *file;
    uint64_t record_id;
    uint32_t order;
};

struct isam_cursor *isam_cursor_new(void)
{
    return calloc(1, sizeof(struct isam_cursor));
}

void isam_cursor_free(struct isam_cursor *p)
{
    if (p == NULL)
        return;

    assert(p->file == NULL);

    free(p);
}

status_t isam_cursor_bind(struct isam_cursor *p, struct isam_file *file,
    uint32_t index_id, uint32_t order)
{
    assert(p != NULL && p->file == NULL);
    assert(file != NULL && file->env != NULL);
    assert(file->dat_fd >= 0 && file->idx_fd >= 0);
    assert(index_id <= ISAM_MAX_INDEXES);
    assert(order == ISAM_CURSOR_ASCENDING ||
        order == ISAM_CURSOR_DESCENDING);

    isam_env_clear_error(file->env);
    if (index_id != ISAM_INDEX_PHYSICAL)
        return fail(ENOTSUP);

    if (file->open_cursors == SIZE_MAX)
        return fail(EOVERFLOW);

    file->open_cursors++;
    p->file = file;
    p->order = order;
    p->record_id = 0;
    return success;
}

status_t isam_cursor_unbind(struct isam_cursor *p)
{
    assert(p != NULL && p->file != NULL);
    assert(p->file->open_cursors > 0);

    isam_env_clear_error(p->file->env);
    p->file->open_cursors--;
    p->file = NULL;
    return success;
}

status_t isam_cursor_find(
    struct isam_cursor *p,
    const void *key,
    size_t keylen,
    enum isam_seek seek)
{
    assert(p != NULL && p->file != NULL);
    assert(key != NULL);
    assert(keylen > 0);
    assert(seek == ISAM_EQ || seek == ISAM_GT || seek == ISAM_GE ||
        seek == ISAM_LT || seek == ISAM_LE);

    isam_env_clear_error(p->file->env);
    (void)key;
    (void)keylen;
    (void)seek;
    return fail(ENOSYS);
}

/* Start just outside the file for first/last, otherwise at the current
 * slot. Only commit a new position after a live slot or a clean end. */
static status_t scan_locked(struct isam_cursor *p, bool ascending, bool restart)
{
    assert(p != NULL && p->file != NULL);
    assert(p->file->record_len > 0 && p->file->dat_fd >= 0);

    if (!restart && p->record_id == 0)
        return fail(ENODATA);

    const struct isam_file *file = p->file;
    const struct isam_io_ops *ops = isam_env_get_io_ops(file->env);
    off_t size;
    if (!isam_io_get_size(ops, file->dat_fd, &size))
        return failure;

    uint64_t count;
    if (!isam_dat_slot_count(size, file->record_len, &count))
        return failure;

    uint64_t id = p->record_id;
    if (restart)
        id = ascending ? 0 : count + 1;
    else if (id > count)
        return fail(EIO);

    while (ascending ? id < count : id > 1) {
        if (ascending)
            id++;
        else
            id--;

        off_t offset;
        if (!isam_dat_slot_offset(id, file->record_len, &offset))
            return failure;

        unsigned char state;
        if (!isam_io_read_exact(ops, file->dat_fd, offset, &state, 1))
            return failure;

        if (state == ISAM_DAT_SLOT_DELETED)
            continue;

        if (state != ISAM_DAT_SLOT_LIVE)
            return fail(EIO);

        p->record_id = id;
        return success;
    }

    p->record_id = 0;
    return fail(ENOENT);
}

static status_t scan(struct isam_cursor *p, bool ascending, bool restart)
{
    assert(p != NULL && p->file != NULL);
    assert(p->file->record_len > 0 && p->file->dat_fd >= 0);

    if (!isam_file_read_lock(p->file))
        return failure;

    return isam_file_unlock(p->file, scan_locked(p, ascending, restart));
}

status_t isam_cursor_first(struct isam_cursor *p)
{
    assert(p != NULL && p->file != NULL);

    return scan(p, p->order == ISAM_CURSOR_ASCENDING, true);
}

status_t isam_cursor_last(struct isam_cursor *p)
{
    assert(p != NULL && p->file != NULL);

    return scan(p, p->order == ISAM_CURSOR_DESCENDING, true);
}

status_t isam_cursor_next(struct isam_cursor *p)
{
    assert(p != NULL && p->file != NULL);

    return scan(p, p->order == ISAM_CURSOR_ASCENDING, false);
}

status_t isam_cursor_prev(struct isam_cursor *p)
{
    assert(p != NULL && p->file != NULL);

    return scan(p, p->order == ISAM_CURSOR_DESCENDING, false);
}

status_t isam_cursor_get(
    struct isam_cursor *p,
    uint64_t *out_record_id,
    void *dest,
    size_t destsize,
    size_t *out_record_len)
{
    assert(p != NULL && p->file != NULL);
    assert(out_record_id != NULL);
    assert(dest != NULL);
    assert(out_record_len != NULL);

    isam_env_clear_error(p->file->env);
    if (p->record_id == 0)
        return fail(ENODATA);

    if (!isam_record_get(p->file, p->record_id, dest, destsize, out_record_len))
        return failure;

    *out_record_id = p->record_id;
    return success;
}

struct isam_cursor *isam_cursor_open(struct isam_file *file,
    uint32_t index_id, uint32_t order)
{
    assert(file != NULL && file->env != NULL);
    assert(index_id <= ISAM_MAX_INDEXES);
    assert(order == ISAM_CURSOR_ASCENDING || order == ISAM_CURSOR_DESCENDING);

    isam_env_clear_error(file->env);
    struct isam_cursor *p = isam_cursor_new();
    if (p == NULL)
        return NULL;

    if (!isam_cursor_bind(p, file, index_id, order)) {
        int cause = errno;
        isam_cursor_free(p);
        errno = cause;
        return NULL;
    }

    return p;
}

status_t isam_cursor_close(struct isam_cursor *p)
{
    assert(p != NULL && p->file != NULL);

    status_t result = isam_cursor_unbind(p);
    isam_cursor_free(p);
    return result;
}
