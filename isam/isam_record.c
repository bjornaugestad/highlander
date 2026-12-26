#include "isam.h"
#include "isam_dat.h"
#include "isam_idx.h"
#include "isam_key.h"
#include "isam_node.h"
#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include <assert.h>
#include <errno.h>

/* Locate an existing slot without interpreting its state. */
static status_t record_offset(const struct isam_file *p,
    uint64_t record_id, off_t *out_offset, uint64_t *out_nslots)
{
    assert(p != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);
    assert(out_offset != NULL);
    assert(out_nslots != NULL);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    off_t size;
    if (!isam_io_get_size(ops, p->dat_fd, &size))
        return failure;

    uint64_t nslots;
    if (!isam_dat_slot_count(size, p->record_len, &nslots))
        return failure;

    if (record_id == 0 || record_id > nslots)
        return fail(ENOENT);

    off_t offset;
    if (!isam_dat_slot_offset(record_id, p->record_len, &offset))
        return failure;

    assert(offset >= ISAM_DAT_PREFIX_LEN && offset < size);

    *out_offset = offset;
    *out_nslots = nslots;
    return success;
}

static status_t reuse_slot(struct isam_file *p, uint64_t id,
    const void *src)
{
    assert(p != NULL && p->env != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(id > 0 && src != NULL && p->record_len > 0);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    off_t offset;
    uint64_t nslots;
    if (!record_offset(p, id, &offset, &nslots))
        return failure;

    unsigned char state;
    if (!isam_io_read_exact(ops, p->dat_fd, offset, &state, 1))
        return failure;

    if (state != ISAM_DAT_SLOT_DELETED)
        return fail(EIO);

    uint64_t popped;
    if (!isam_idx_record_pop(ops, p->idx_fd, nslots, &popped))
        return failure;

    if (popped != id)
        return fail(EIO);

    if (!isam_io_write_exact(ops, p->dat_fd, offset + 1, src, p->record_len))
        return failure;

    state = ISAM_DAT_SLOT_LIVE;
    return isam_io_write_exact(ops, p->dat_fd, offset, &state, 1);
}

static status_t check_insert_keys(const struct isam_file *p, const void *src)
{
    assert(p != NULL && p->indexed && p->schema != NULL);
    assert(src != NULL);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    struct isam_idx_header header;
    uint64_t npages;
    if (!isam_idx_read_metadata(ops, p->idx_fd, &header, &npages))
        return failure;

    if (header.record_len != p->record_len)
        return fail(EIO);

    for (uint32_t id = ISAM_INDEX_PRIMARY; id <= ISAM_MAX_INDEXES; id++) {
        const struct isam_index_def *def = isam_schema_get_index(p->schema, id);
        if (!def)
            continue;

        if (isam_index_def_get_flags(def) != ISAM_INDEX_UNIQUE)
            return fail(ENOTSUP);

        unsigned char key[240];
        if (isam_index_def_get_key_len(def) > sizeof key)
            return fail(E2BIG);

        if (!isam_key_extract(def, src, p->record_len, key, sizeof key))
            return failure;

        struct isam_tree tree = {
            ops, p->idx_fd, p->schema, id, npages, header.roots[id - 1]
        };
        uint64_t found;
        if (isam_tree_lookup(&tree, key, ISAM_SEEK_EQ, &found))
            return fail(EEXIST);

        if (errno != ENOENT || isam_io_pending() != NULL)
            return failure;
    }

    return success;
}

static status_t insert_keys(const struct isam_file *p, const void *src,
    uint64_t record_id)
{
    assert(p != NULL && p->indexed && p->schema != NULL);
    assert(src != NULL && record_id > 0);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    for (uint32_t id = ISAM_INDEX_PRIMARY; id <= ISAM_MAX_INDEXES; id++) {
        const struct isam_index_def *def = isam_schema_get_index(p->schema, id);
        if (!def)
            continue;

        unsigned char key[240];
        if (!isam_key_extract(def, src, p->record_len, key, sizeof key) ||
            !isam_tree_insert(ops, p->idx_fd, p->schema, id, key, record_id))
            return failure;
    }

    return success;
}

static status_t insert_locked(
    struct isam_file *p,
    const void *src,
    uint64_t *out_record_id)
{
    assert(p != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);
    assert(src != NULL);
    assert(out_record_id != NULL);

    if (p->indexed && !check_insert_keys(p, src))
        return failure;

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    off_t size;
    if (!isam_io_get_size(ops, p->dat_fd, &size))
        return failure;

    uint64_t nslots;
    if (!isam_dat_slot_count(size, p->record_len, &nslots))
        return failure;

    uint64_t id;
    if (!isam_idx_record_peek(ops, p->idx_fd, nslots, &id))
        return failure;

    if (id != 0) {
        if (!reuse_slot(p, id, src))
            return failure;
    } else {
        off_t end;
        if (__builtin_add_overflow(nslots, 1, &id) ||
            __builtin_add_overflow(size, p->record_len + 1, &end))
            return fail(EOVERFLOW);

        const unsigned char state = ISAM_DAT_SLOT_LIVE;
        if (!isam_io_write_exact(ops, p->dat_fd, size, &state, 1))
            return failure;

        if (!isam_io_write_exact(ops, p->dat_fd, size + 1, src, p->record_len))
            return failure;
    }

    if (p->indexed && !insert_keys(p, src, id))
        return failure;

    *out_record_id = id;
    return success;
}

status_t isam_record_insert(
    struct isam_file *p,
    const void *src,
    uint64_t *out_record_id)
{
    assert(p != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);
    assert(src != NULL);
    assert(out_record_id != NULL);

    if (!isam_file_write_lock(p))
        return failure;

    return isam_file_write_unlock(p, insert_locked(p, src, out_record_id));
}

static status_t check_live_slot(const struct isam_file *p, off_t offset)
{
    assert(p != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(p->env != NULL);
    assert(offset >= ISAM_DAT_PREFIX_LEN);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    unsigned char state;
    if (!isam_io_read_exact(ops, p->dat_fd, offset, &state, sizeof state))
        return failure;

    if (state == ISAM_DAT_SLOT_DELETED)
        return fail(ENOENT);

    if (state != ISAM_DAT_SLOT_LIVE)
        return fail(EIO);

    return success;
}

static status_t get_locked(
    struct isam_file *p,
    uint64_t record_id,
    void *dest)
{
    assert(p != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);
    assert(dest != NULL);

    off_t offset;
    uint64_t nslots;
    if (!record_offset(p, record_id, &offset, &nslots))
        return failure;

    if (!check_live_slot(p, offset))
        return failure;

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    return isam_io_read_exact(ops, p->dat_fd, offset + 1, dest, p->record_len);
}

status_t isam_record_get(
    struct isam_file *p,
    uint64_t record_id,
    void *dest)
{
    assert(p != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);
    assert(dest != NULL);

    if (!isam_file_read_lock(p))
        return failure;

    return isam_file_unlock(p, get_locked(p, record_id, dest));
}

static status_t find_locked(struct isam_file *p, uint32_t index_id,
    void *record, uint64_t *out_record_id)
{
    assert(p != NULL && p->env != NULL && p->schema != NULL);
    assert(index_id >= ISAM_INDEX_PRIMARY && index_id <= ISAM_MAX_INDEXES);
    assert(record != NULL && out_record_id != NULL);

    const struct isam_index_def *def = isam_schema_get_index(p->schema, index_id);
    if (def == NULL)
        return fail(EINVAL);

    if (isam_index_def_get_flags(def) != ISAM_INDEX_UNIQUE)
        return fail(ENOTSUP);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    struct isam_tree tree;
    if (!isam_tree_read(ops, p->idx_fd, p->schema, index_id, &tree))
        return failure;

    unsigned char key[240];
    uint64_t id;
    if (!isam_key_extract(def, record, p->record_len, key, sizeof key) ||
        !isam_tree_lookup(&tree, key, ISAM_SEEK_EQ, &id) ||
        !isam_read_hit_locked(p, def, key, id, record))
        return failure;

    *out_record_id = id;
    return success;
}

status_t isam_read_hit_locked(struct isam_file *p, const struct isam_index_def *def,
    const unsigned char *key, uint64_t id, void *record)
{
    assert(p != NULL && def != NULL && key != NULL);
    assert(id > 0 && record != NULL);

    unsigned char actual[240];
    if (!get_locked(p, id, record)) {
        if (errno == ENOENT && isam_io_pending() == NULL)
            return fail(EIO);

        return failure;
    }

    size_t len = isam_index_def_get_key_len(def);
    int cmp;
    if (!isam_key_extract(def, record, p->record_len, actual, sizeof actual) ||
        !isam_key_compare(def, key, len, actual, len, &cmp))
        return failure;

    if (cmp != 0)
        return fail(EIO);

    return success;
}

status_t isam_record_find(struct isam_file *p, uint32_t index_id,
    void *record, uint64_t *out_record_id)
{
    assert(p != NULL && p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(p->env != NULL && p->record_len > 0);
    assert(index_id >= ISAM_INDEX_PRIMARY && index_id <= ISAM_MAX_INDEXES);
    assert(record != NULL && out_record_id != NULL);

    if (!isam_file_read_lock(p))
        return failure;

    return isam_file_unlock(p, find_locked(p, index_id, record, out_record_id));
}

static status_t update_locked(
    struct isam_file *p,
    uint64_t record_id,
    const void *src)
{
    assert(p != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);
    assert(src != NULL);

    if (p->indexed)
        return fail(ENOTSUP);

    off_t offset;
    uint64_t nslots;
    if (!record_offset(p, record_id, &offset, &nslots))
        return failure;

    if (!check_live_slot(p, offset))
        return failure;

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    return isam_io_write_exact(ops, p->dat_fd, offset + 1, src, p->record_len);
}

status_t isam_record_update(
    struct isam_file *p,
    uint64_t record_id,
    const void *src)
{
    assert(p != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);
    assert(src != NULL);

    if (!isam_file_write_lock(p))
        return failure;

    return isam_file_write_unlock(p, update_locked(p, record_id, src));
}

static status_t delete_locked(
    struct isam_file *p,
    uint64_t record_id)
{
    assert(p != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);

    if (p->indexed)
        return fail(ENOTSUP);

    off_t offset;
    uint64_t nslots;
    if (!record_offset(p, record_id, &offset, &nslots))
        return failure;

    if (!check_live_slot(p, offset))
        return failure;

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    const unsigned char state = ISAM_DAT_SLOT_DELETED;
    if (!isam_io_write_exact(ops, p->dat_fd, offset, &state, sizeof state))
        return failure;

    return isam_idx_record_push(ops, p->idx_fd, nslots, record_id);
}

status_t isam_record_delete(
    struct isam_file *p,
    uint64_t record_id)
{
    assert(p != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(p->env != NULL);
    assert(p->record_len > 0);

    if (!isam_file_write_lock(p))
        return failure;

    return isam_file_write_unlock(p, delete_locked(p, record_id));
}
