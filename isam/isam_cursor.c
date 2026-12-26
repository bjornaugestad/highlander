#include "isam_handle_internal.h"
#include "isam.h"
#include "isam_dat.h"
#include "isam_key.h"
#include "isam_node.h"
#include <string.h>
#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include <stdbool.h>
#include <stdlib.h>

struct isam_cursor {
    struct isam_file *file;
    uint64_t record_id;
    bool pending;
    uint32_t index_id;
    unsigned char key[240];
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
    uint32_t index_id)
{
    assert(p != NULL && p->file == NULL);
    assert(file != NULL && file->env != NULL);
    assert(file->dat_fd >= 0 && file->idx_fd >= 0);
    assert(index_id <= ISAM_MAX_INDEXES);

    isam_env_clear_error(file->env);
    if (index_id != ISAM_INDEX_PHYSICAL) {
        const struct isam_index_def *def = isam_schema_get_index(file->schema, index_id);
        if (!def)
            return fail(EINVAL);

        if (isam_index_def_get_flags(def) != ISAM_INDEX_UNIQUE)
            return fail(ENOTSUP);

        if (isam_index_def_get_key_len(def) > sizeof p->key)
            return fail(E2BIG);
    }

    if (file->open_cursors == SIZE_MAX)
        return fail(EOVERFLOW);

    file->open_cursors++;
    p->file = file;
    p->index_id = index_id;
    p->pending = false;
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

/* A NULL record means start. Commit only a complete result or clean EOF. */
static status_t scan_locked(struct isam_cursor *p, void *record,
    uint64_t *out_record_id, enum isam_mode mode)
{
    assert(p != NULL && p->file != NULL);
    assert(p->file->record_len > 0 && p->file->dat_fd >= 0);
    assert(record != NULL || mode == ISAM_FIRST || mode == ISAM_LAST);

    bool restart = mode == ISAM_FIRST || mode == ISAM_LAST;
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
    bool forward = mode == ISAM_FIRST || mode == ISAM_NEXT;
    if (restart)
        id = forward ? 1 : count;
    else if (id > count)
        return fail(EIO);
    else if (!p->pending && mode != ISAM_CURR)
        id = forward ? id + 1 : id - 1;

    while (id > 0 && id <= count) {
        off_t offset;
        if (!isam_dat_slot_offset(id, file->record_len, &offset))
            return failure;

        unsigned char state;
        if (!isam_io_read_exact(ops, file->dat_fd, offset, &state, 1))
            return failure;

        if (state == ISAM_DAT_SLOT_DELETED) {
            if (mode == ISAM_CURR)
                return fail(ENOENT);

            id = forward ? id + 1 : id - 1;
            continue;
        }

        if (state != ISAM_DAT_SLOT_LIVE)
            return fail(EIO);

        if (record && !isam_io_read_exact(ops, file->dat_fd, offset + 1,
            record, file->record_len))
            return failure;

        p->record_id = id;
        p->pending = record == NULL;
        if (out_record_id)
            *out_record_id = id;

        return success;
    }

    p->record_id = 0;
    p->pending = false;
    return fail(ENOENT);
}

static bool keyed(enum isam_mode mode)
{
    return mode == ISAM_EQ || mode == ISAM_GT || mode == ISAM_GE;
}

/* Start has no destination. A read can use the same record for the
 * query and result because extraction precedes any payload transfer. */
static status_t indexed_locked(struct isam_cursor *p, const void *query,
    size_t keylen, void *record, uint64_t *out_record_id, enum isam_mode mode)
{
    assert(p != NULL && p->file != NULL && p->index_id != ISAM_INDEX_PHYSICAL);
    assert(mode == ISAM_FIRST || mode == ISAM_LAST || mode == ISAM_CURR ||
        mode == ISAM_NEXT || mode == ISAM_PREV || keyed(mode));
    assert(!keyed(mode) || query != NULL);
    assert(record != NULL || out_record_id == NULL);

    struct isam_file *file = p->file;
    const struct isam_index_def *def = isam_schema_get_index(file->schema, p->index_id);
    size_t len = isam_index_def_get_key_len(def);
    unsigned char input[240], match[240];
    struct isam_index_def shortened;
    const struct isam_index_def *prefix = NULL;
    const unsigned char *key = NULL;
    enum isam_seek seek;
    bool reread = false;
    if (keyed(mode)) {
        if (keylen > len)
            return fail(EINVAL);

        if (keylen && keylen < len) {
            if (!isam_key_prefix(def, keylen, &shortened))
                return failure;

            prefix = &shortened;
        }

        if (!isam_key_extract(prefix ? prefix : def, query, file->record_len,
            input, sizeof input))
            return failure;

        key = input;
        seek = mode == ISAM_EQ ? ISAM_SEEK_EQ :
            mode == ISAM_GT ? ISAM_SEEK_GT : ISAM_SEEK_GE;
    } else if (mode == ISAM_FIRST || mode == ISAM_LAST) {
        seek = mode == ISAM_FIRST ? ISAM_SEEK_GE : ISAM_SEEK_LE;
    } else {
        if (!p->record_id)
            return fail(ENODATA);

        key = p->key;
        reread = p->pending || mode == ISAM_CURR;
        seek = reread ? ISAM_SEEK_EQ :
            mode == ISAM_NEXT ? ISAM_SEEK_GT : ISAM_SEEK_LT;
    }

    const struct isam_io_ops *ops = isam_env_get_io_ops(file->env);
    struct isam_tree tree;
    if (!isam_tree_read(ops, file->idx_fd, file->schema, p->index_id, &tree))
        return failure;

    uint64_t id;
    status_t hit = isam_tree_select(&tree, key, seek, prefix, match, &id);
    if (reread && (!hit || id != p->record_id)) {
        if (!hit && (errno != ENOENT || isam_io_pending()))
            return failure;

        /* Missing or replaced. CURR leaves the movement anchor intact.
         * First NEXT/PREV after start resumes beyond the vanished hit. */
        if (mode == ISAM_CURR)
            return fail(ENOENT);

        seek = mode == ISAM_NEXT ? ISAM_SEEK_GT : ISAM_SEEK_LT;
        hit = isam_tree_select(&tree, key, seek, NULL, match, &id);
    }

    if (!hit) {
        if (errno == ENOENT && !isam_io_pending()) {
            p->record_id = 0;
            p->pending = false;
        }

        return failure;
    }

    if (record && !isam_read_hit_locked(file, def, match, id, record))
        return failure;

    memcpy(p->key, match, len);
    p->record_id = id;
    p->pending = record == NULL;
    if (out_record_id)
        *out_record_id = id;

    return success;
}

status_t isam_cursor_start(struct isam_cursor *p, const void *record,
    size_t keylen, enum isam_mode mode)
{
    assert(p != NULL && p->file != NULL);
    assert(!keyed(mode) || p->index_id == ISAM_INDEX_PHYSICAL || record != NULL);

    if (mode != ISAM_FIRST && mode != ISAM_LAST &&
        (!keyed(mode) || p->index_id == ISAM_INDEX_PHYSICAL)) {
        isam_env_clear_error(p->file->env);
        return fail(ENOTSUP);
    }

    if (!isam_file_read_lock(p->file))
        return failure;

    status_t result = p->index_id == ISAM_INDEX_PHYSICAL
        ? scan_locked(p, NULL, NULL, mode)
        : indexed_locked(p, record, keylen, NULL, NULL, mode);
    return isam_file_unlock(p->file, result);
}

status_t isam_cursor_read(struct isam_cursor *p, void *record,
    uint64_t *out_record_id, enum isam_mode mode)
{
    assert(p != NULL && p->file != NULL);
    assert(record != NULL);
    assert(mode == ISAM_FIRST || mode == ISAM_LAST || mode == ISAM_CURR ||
        mode == ISAM_NEXT || mode == ISAM_PREV || keyed(mode));

    if (keyed(mode) && p->index_id == ISAM_INDEX_PHYSICAL) {
        isam_env_clear_error(p->file->env);
        return fail(ENOTSUP);
    }

    if (!isam_file_read_lock(p->file))
        return failure;

    status_t result = p->index_id == ISAM_INDEX_PHYSICAL
        ? scan_locked(p, record, out_record_id, mode)
        : indexed_locked(p, record, 0, record, out_record_id, mode);
    return isam_file_unlock(p->file, result);
}

struct isam_cursor *isam_cursor_open(struct isam_file *file,
    uint32_t index_id)
{
    assert(file != NULL && file->env != NULL);
    assert(index_id <= ISAM_MAX_INDEXES);

    isam_env_clear_error(file->env);
    struct isam_cursor *p = isam_cursor_new();
    if (p == NULL)
        return NULL;

    if (!isam_cursor_bind(p, file, index_id)) {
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
