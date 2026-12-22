#include "isam.h"
#include "isam_dat.h"
#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include <assert.h>
#include <errno.h>

/* Select the next slot without modifying the file. */
static status_t allocate_slot(const struct isam_file *p,
    off_t *out_offset, uint64_t *out_record_id)
{
    assert(p != NULL);
    assert(p->fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);
    assert(out_offset != NULL);
    assert(out_record_id != NULL);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    off_t size;
    if (!isam_io_get_size(ops, p->fd, &size))
        return failure;

    uint64_t nslots;
    if (!isam_dat_slot_count(size, p->record_len, &nslots))
        return failure;

    uint64_t id;
    off_t end;
    if (__builtin_add_overflow(nslots, 1, &id) ||
        __builtin_add_overflow(size, p->record_len + 1, &end))
        return fail(EOVERFLOW);

    *out_offset = size;
    *out_record_id = id;
    return success;
}

status_t isam_record_insert(
    struct isam_file *p,
    const void *src,
    size_t srclen,
    uint64_t *out_record_id)
{
    assert(p != NULL);
    assert(p->fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);
    assert(src != NULL);
    assert(srclen == p->record_len);
    assert(out_record_id != NULL);

    off_t offset;
    uint64_t id;
    if (!allocate_slot(p, &offset, &id))
        return failure;

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    const unsigned char state = ISAM_DAT_SLOT_LIVE;
    if (!isam_io_write_exact(ops, p->fd, offset, &state, sizeof state))
        return failure;

    if (!isam_io_write_exact(ops, p->fd, offset + 1, src, srclen))
        return failure;

    *out_record_id = id;
    return success;
}

/* Locate an existing slot without interpreting its state. */
static status_t record_offset(const struct isam_file *p,
    uint64_t record_id, off_t *out_offset)
{
    assert(p != NULL);
    assert(p->fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);
    assert(out_offset != NULL);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    off_t size;
    if (!isam_io_get_size(ops, p->fd, &size))
        return failure;

    uint64_t nslots;
    if (!isam_dat_slot_count(size, p->record_len, &nslots))
        return failure;

    if (record_id == 0 || record_id > nslots)
        return fail(ENOENT);

    off_t offset;
    if (__builtin_mul_overflow(record_id - 1, p->record_len + 1, &offset) ||
        __builtin_add_overflow(offset, ISAM_DAT_HEADER_LEN, &offset))
        return fail(EOVERFLOW);

    assert(offset >= ISAM_DAT_HEADER_LEN && offset < size);

    *out_offset = offset;
    return success;
}

static status_t check_live_slot(const struct isam_file *p, off_t offset)
{
    assert(p != NULL);
    assert(p->fd >= 0);
    assert(p->env != NULL);
    assert(offset >= ISAM_DAT_HEADER_LEN);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    unsigned char state;
    if (!isam_io_read_exact(ops, p->fd, offset, &state, sizeof state))
        return failure;

    if (state == ISAM_DAT_SLOT_DELETED)
        return fail(ENOENT);

    if (state != ISAM_DAT_SLOT_LIVE)
        return fail(EIO);

    return success;
}

status_t isam_record_get(
    struct isam_file *p,
    uint64_t record_id,
    void *dest,
    size_t destsize,
    size_t *out_record_len)
{
    assert(p != NULL);
    assert(p->fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);
    assert(dest != NULL);
    assert(out_record_len != NULL);

    off_t offset;
    if (!record_offset(p, record_id, &offset))
        return failure;

    if (!check_live_slot(p, offset))
        return failure;

    if (destsize < p->record_len)
        return fail(ENOBUFS);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    if (!isam_io_read_exact(ops, p->fd, offset + 1, dest, p->record_len))
        return failure;

    *out_record_len = p->record_len;
    return success;
}

status_t isam_record_update(
    struct isam_file *p,
    uint64_t record_id,
    const void *src,
    size_t srclen)
{
    assert(p != NULL);
    assert(p->fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);
    assert(src != NULL);
    assert(srclen == p->record_len);

    off_t offset;
    if (!record_offset(p, record_id, &offset))
        return failure;

    if (!check_live_slot(p, offset))
        return failure;

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    return isam_io_write_exact(ops, p->fd, offset + 1, src, srclen);
}

status_t isam_record_delete(
    struct isam_file *p,
    uint64_t record_id)
{
    assert(p != NULL);
    assert(p->fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);

    off_t offset;
    if (!record_offset(p, record_id, &offset))
        return failure;

    if (!check_live_slot(p, offset))
        return failure;

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    const unsigned char zeros[4096] = {0};
    size_t remaining = p->record_len;
    off_t pos = offset + 1;
    while (remaining > 0) {
        size_t len = remaining < sizeof zeros ? remaining : sizeof zeros;
        if (!isam_io_write_exact(ops, p->fd, pos, zeros, len))
            return failure;

        /* The validated slot bounds cover the entire payload. */
        pos += (off_t)len;
        remaining -= len;
    }

    const unsigned char state = ISAM_DAT_SLOT_DELETED;
    return isam_io_write_exact(ops, p->fd, offset, &state, sizeof state);
}
