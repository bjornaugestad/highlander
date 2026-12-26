#include "isam_node.h"
#include "isam_dat.h"
#include "isam_bitset.h"
#include "isam_key.h"
#include "isam_codec.h"
#include <string.h>

/* BTREE-1. Entry widths depend only on the definition and level. */
enum { KIND = 4, HEADER = 16, PAYLOAD = ISAM_IDX_PAGE_SIZE - HEADER };

_Static_assert(ISAM_IDX_PAGE_SIZE == 4096, "Unexpected BTREE-1 page size");
_Static_assert(ISAM_MAX_INDEXES <= UINT8_MAX, "Index ID too wide");
_Static_assert(PAYLOAD / 9 <= UINT16_MAX, "Entry count too wide");

struct layout {
    size_t key_len;
    size_t stride;
    bool record;
    bool child;
};

static status_t layout(const struct isam_index_def *def, uint8_t level,
    struct layout *out)
{
    assert(def != NULL);
    assert(out != NULL);

    size_t k = isam_index_def_get_key_len(def);
    if (k == 0)
        return fail(EINVAL);

    if (k > 240)
        return fail(E2BIG);

    out->key_len = k;
    out->child = level != 0;
    out->record = level == 0 ||
        isam_index_def_get_flags(def) == ISAM_INDEX_DUPLICATES;
    out->stride = k + (out->child && out->record ? 16 : 8);
    return success;
}

status_t isam_node_encode(const struct isam_schema *schema, uint32_t id,
    const struct isam_node *p, unsigned char *dest, size_t len)
{
    assert(schema != NULL);
    assert(id >= 1 && id <= ISAM_MAX_INDEXES);
    assert(p != NULL);
    assert(dest != NULL);

    if (len < ISAM_IDX_PAGE_SIZE)
        return fail(ENOBUFS);

    struct layout l;
    if (!layout(isam_schema_get_index(schema, id), p->level, &l))
        return failure;

    if (p->count > PAYLOAD / l.stride)
        return fail(ENOSPC);

    if ((!l.child && !p->count) ||
        (l.child ? p->final_child < ISAM_FIRST_DYNAMIC : p->final_child != 0))
        return fail(EINVAL);

    for (size_t i = 0; i < p->count; i++) {
        const struct isam_node_entry *e = &p->entries[i];
        assert(e->key != NULL);

        if (l.record != (e->record_id != 0) ||
            (l.child ? e->child_id < ISAM_FIRST_DYNAMIC : e->child_id != 0))
            return fail(EINVAL);
    }

    isam_encode_uint(dest, 4, KIND);
    isam_encode_uint(dest + 4, 2, p->count);
    dest[6] = (unsigned char)id;
    dest[7] = p->level;
    isam_encode_uint(dest + 8, 8, p->final_child);
    unsigned char *pos = dest + HEADER;
    for (size_t i = 0; i < p->count; i++, pos += l.stride) {
        const struct isam_node_entry *e = &p->entries[i];
        memcpy(pos, e->key, l.key_len);
        if (l.record)
            isam_encode_uint(pos + l.key_len, 8, e->record_id);

        if (l.child)
            isam_encode_uint(pos + l.stride - 8, 8, e->child_id);
    }

    memset(pos, 0, PAYLOAD - p->count * l.stride);
    return success;
}

status_t isam_node_decode(const struct isam_schema *schema, uint32_t id,
    const unsigned char *src, size_t len, struct isam_node *out)
{
    assert(schema != NULL);
    assert(id >= 1 && id <= ISAM_MAX_INDEXES);
    assert(src != NULL);
    assert(out != NULL);

    if (len < ISAM_IDX_PAGE_SIZE)
        return fail(EIO);

    if (isam_decode_uint(src, 4) != KIND || src[6] != id)
        return fail(EIO);

    struct layout l;
    if (!layout(isam_schema_get_index(schema, id), src[7], &l))
        return failure;

    size_t count = isam_decode_uint(src + 4, 2);
    uint64_t final_child = isam_decode_uint(src + 8, 8);
    if (count > PAYLOAD / l.stride || (!l.child && !count) ||
        (l.child ? final_child < ISAM_FIRST_DYNAMIC : final_child != 0))
        return fail(EIO);

    /* Validate every stored ID before publishing any borrowed keys. */
    const unsigned char *pos = src + HEADER;
    for (size_t i = 0; i < count; i++, pos += l.stride) {
        if ((l.record && isam_all_zero(pos + l.key_len, 8)) ||
            (l.child && isam_decode_uint(pos + l.stride - 8, 8) < ISAM_FIRST_DYNAMIC))
            return fail(EIO);
    }

    size_t slack = PAYLOAD - count * l.stride;
    if (slack && !isam_all_zero(pos, slack))
        return fail(EIO);

    out->count = count;
    out->level = src[7];
    out->final_child = final_child;
    pos = src + HEADER;
    for (size_t i = 0; i < count; i++, pos += l.stride) {
        struct isam_node_entry *e = &out->entries[i];
        e->key = pos;
        e->record_id = l.record ? isam_decode_uint(pos + l.key_len, 8) : 0;
        e->child_id = l.child ? isam_decode_uint(pos + l.stride - 8, 8) : 0;
    }

    return success;
}

/* HI-KEY-008. Zero requests logical comparison without an ID tie. */
static status_t entry_compare(const struct isam_index_def *def,
    const struct isam_node_entry *entry, const unsigned char *key,
    uint64_t record_id, int *result)
{
    assert(def != NULL);
    assert(entry != NULL && entry->key != NULL);
    assert(entry->record_id || entry->child_id);
    assert(entry->record_id || isam_index_def_get_flags(def) == ISAM_INDEX_UNIQUE);
    assert(key != NULL);
    assert(result != NULL);

    size_t k = isam_index_def_get_key_len(def);
    if (!isam_key_compare(def, entry->key, k, key, k, result))
        return failure;

    if (!*result && record_id &&
        isam_index_def_get_flags(def) == ISAM_INDEX_DUPLICATES)
        *result = (entry->record_id > record_id) - (entry->record_id < record_id);

    return success;
}

status_t isam_node_check_order(const struct isam_node *p,
    const struct isam_index_def *def)
{
    assert(p != NULL && (p->level != 0) == (p->final_child != 0));
    assert(p->count <= PAYLOAD / 9);
    assert(def != NULL);

    for (size_t i = 1; i < p->count; i++) {
        const struct isam_node_entry *e = &p->entries[i];
        int result;
        if (!entry_compare(def, e - 1, e->key, e->record_id, &result))
            return failure;

        if (result >= 0)
            return fail(EIO);
    }

    return success;
}

/* Find the first qualifying separator or leaf entry. Only a pair
 * search can stop immediately on equality in a duplicate run. */
static status_t locate(const struct isam_node *p,
    const struct isam_index_def *def, const unsigned char *key,
    enum isam_bound bound, uint64_t record_id, size_t *pos, bool *equal)
{
    assert(p != NULL && (p->level != 0) == (p->final_child != 0));
    assert(p->count <= PAYLOAD / 9);
    assert(def != NULL && key != NULL);
    assert(bound == ISAM_BOUND_PAIR || bound == ISAM_BOUND_LOWER ||
        bound == ISAM_BOUND_UPPER);
    assert((bound == ISAM_BOUND_PAIR) == (record_id != 0));
    assert(pos != NULL && equal != NULL);

    size_t lo = 0, hi = p->count;
    *equal = false;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int result;
        if (!entry_compare(def, &p->entries[mid], key, record_id, &result))
            return failure;

        if (!result && bound == ISAM_BOUND_PAIR) {
            *equal = true;
            *pos = mid;
            return success;
        }

        if (result < 0 || (!result && bound == ISAM_BOUND_UPPER))
            lo = mid + 1;
        else
            hi = mid;
    }

    *pos = lo;
    return success;
}

status_t isam_node_route(const struct isam_node *p,
    const struct isam_index_def *def, const unsigned char *key,
    enum isam_bound bound, uint64_t record_id, uint64_t *out_child)
{
    assert(p != NULL && p->level && p->final_child);
    assert(p->count <= PAYLOAD / 9);
    assert(def != NULL && key != NULL);
    assert(bound == ISAM_BOUND_PAIR || bound == ISAM_BOUND_LOWER ||
        bound == ISAM_BOUND_UPPER);
    assert((bound == ISAM_BOUND_PAIR) == (record_id != 0));
    assert(out_child != NULL);

    size_t pos;
    bool equal;
    if (!locate(p, def, key, bound, record_id, &pos, &equal))
        return failure;

    *out_child = pos == p->count ? p->final_child : p->entries[pos].child_id;
    assert(*out_child != 0);

    return success;
}

static void insert_at(struct isam_node *p, size_t pos,
    struct isam_node_entry entry)
{
    assert(p != NULL && (p->level != 0) == (p->final_child != 0));
    assert(pos <= p->count && p->count < PAYLOAD / 9);
    assert(entry.key != NULL && (entry.record_id || entry.child_id));
    assert((p->level != 0) == (entry.child_id != 0));

    struct isam_node_entry *e = &p->entries[pos];
    if (pos < p->count)
        memmove(e + 1, e, (p->count - pos) * sizeof *e);

    *e = entry;
    p->count++;
}

/* Keep the median on the left for now. Internal nodes promote it
 * after distributing the entries. Leaves retain it permanently.
 */
static void split_at(struct isam_node *p, size_t pos,
    struct isam_node_entry entry, struct isam_node *right)
{
    assert(p != NULL && p->count && p->count <= PAYLOAD / 9);
    assert(pos <= p->count && entry.key != NULL);
    assert((p->level != 0) == (p->final_child != 0));
    assert((p->level != 0) == (entry.child_id != 0));
    assert(entry.record_id || entry.child_id);
    assert(right != NULL && right != p);

    size_t left_count = p->count / 2 + 1;
    size_t keep = pos < left_count ? left_count - 1 : left_count;
    right->level = p->level;
    right->final_child = p->final_child;
    right->count = p->count - keep;
    size_t bytes = right->count * sizeof p->entries[0];
    memcpy(right->entries, p->entries + keep, bytes);
    memset(p->entries + keep, 0, bytes);
    p->count = keep;
    if (pos < left_count)
        insert_at(p, pos, entry);
    else
        insert_at(right, pos - keep, entry);

    assert(p->count == left_count);
    assert(right->count && right->count <= left_count);

}

/* Validate the saved path against the parent before changing it. */
static status_t check_separator(const struct isam_node *p,
    const struct isam_index_def *def, size_t pos, struct isam_node_entry sep)
{
    assert(p != NULL && p->level && p->final_child);
    assert(pos <= p->count && p->count <= PAYLOAD / 9);
    assert(def != NULL && sep.key != NULL && sep.child_id);
    assert((sep.record_id != 0) ==
        (isam_index_def_get_flags(def) == ISAM_INDEX_DUPLICATES));

    uint64_t old = pos == p->count ? p->final_child : p->entries[pos].child_id;
    if (old != sep.child_id)
        return fail(EIO);

    int cmp;
    if (pos) {
        if (!entry_compare(def, &p->entries[pos - 1], sep.key, sep.record_id, &cmp))
            return failure;

        if (cmp >= 0)
            return fail(EIO);
    }

    if (pos < p->count) {
        if (!entry_compare(def, &p->entries[pos], sep.key, sep.record_id, &cmp))
            return failure;

        if (cmp <= 0)
            return fail(EIO);
    }

    return success;
}

status_t isam_branch_lower(struct isam_node *p, const struct isam_index_def *def,
    size_t pos, struct isam_node_entry sep)
{
    assert(p != NULL && p->level && p->final_child);
    assert(pos < p->count && p->count <= PAYLOAD / 9);
    assert(def != NULL && sep.key != NULL && sep.child_id);

    if (!check_separator(p, def, pos, sep))
        return failure;

    p->entries[pos] = sep;
    return success;
}

static void remove_at(struct isam_node *p, size_t pos)
{
    assert(p != NULL && pos < p->count && p->count <= PAYLOAD / 9);

    struct isam_node_entry *e = &p->entries[pos];
    p->count--;
    if (pos < p->count)
        memmove(e, e + 1, (p->count - pos) * sizeof *e);

    p->entries[p->count] = (struct isam_node_entry){0};
}

status_t isam_branch_remove(struct isam_node *p, size_t pos, uint64_t child_id,
    struct isam_node_entry *out_max)
{
    assert(p != NULL && p->level && p->final_child);
    assert(pos <= p->count && p->count <= PAYLOAD / 9);
    assert(child_id && out_max != NULL);

    uint64_t old = pos == p->count ? p->final_child : p->entries[pos].child_id;
    if (old != child_id)
        return fail(EIO);

    *out_max = (struct isam_node_entry){0};
    if (pos < p->count) {
        remove_at(p, pos);
    } else if (pos) {
        /* The predecessor loses its bound when it becomes final. */
        *out_max = p->entries[pos - 1];
        p->final_child = out_max->child_id;
        out_max->child_id = 0;
        remove_at(p, pos - 1);
    } else {
        p->final_child = 0;
    }

    return success;
}

/* The right child inherits the old bound or the final position. */
static void replace_child(struct isam_node *p, size_t pos, uint64_t new_child)
{
    assert(p != NULL && p->level && p->final_child);
    assert(pos <= p->count && new_child);

    if (pos == p->count)
        p->final_child = new_child;
    else
        p->entries[pos].child_id = new_child;
}

status_t isam_branch_insert(struct isam_node *p, const struct isam_index_def *def,
    size_t pos, struct isam_node_entry sep, uint64_t new_child)
{
    assert(p != NULL && p->level && p->final_child);
    assert(pos <= p->count && p->count <= PAYLOAD / 9);
    assert(def != NULL && sep.key != NULL && sep.child_id);
    assert(new_child && new_child != sep.child_id);

    struct layout l;
    if (!layout(def, p->level, &l) || !check_separator(p, def, pos, sep))
        return failure;

    if (p->count >= PAYLOAD / l.stride)
        return fail(ENOSPC);

    replace_child(p, pos, new_child);
    insert_at(p, pos, sep);
    return success;
}

status_t isam_branch_split(struct isam_node *p, const struct isam_index_def *def,
    size_t pos, struct isam_node_entry sep, uint64_t new_child,
    struct isam_node *right, struct isam_node_entry *promoted)
{
    assert(p != NULL && p->level && p->final_child);
    assert(pos <= p->count && p->count && p->count <= PAYLOAD / 9);
    assert(def != NULL && sep.key != NULL && sep.child_id);
    assert(new_child && new_child != sep.child_id);
    assert(right != NULL && right != p && promoted != NULL);
    assert(isam_index_def_get_key_len(def) > 0);
    assert(isam_index_def_get_key_len(def) <= 240);

    if (!check_separator(p, def, pos, sep))
        return failure;

    replace_child(p, pos, new_child);
    split_at(p, pos, sep, right);
    p->count--;
    *promoted = p->entries[p->count];
    p->entries[p->count] = (struct isam_node_entry){0};
    p->final_child = promoted->child_id;
    promoted->child_id = 0;
    return success;
}

status_t isam_leaf_insert(struct isam_node *p, const struct isam_index_def *def,
    const unsigned char *key, uint64_t record_id)
{
    assert(p != NULL && !p->level && !p->final_child);
    assert(p->count <= PAYLOAD / 9);
    assert(def != NULL && key != NULL && record_id);

    struct layout l;
    if (!layout(def, 0, &l))
        return failure;

    size_t pos;
    bool equal;
    if (!locate(p, def, key, ISAM_BOUND_PAIR, record_id, &pos, &equal))
        return failure;

    if (equal)
        return fail(EEXIST);

    if (p->count >= PAYLOAD / l.stride)
        return fail(ENOSPC);

    insert_at(p, pos, (struct isam_node_entry){ key, record_id, 0 });
    return success;
}

status_t isam_leaf_split(struct isam_node *p, const struct isam_index_def *def,
    const unsigned char *key, uint64_t record_id, struct isam_node *right)
{
    assert(p != NULL && !p->level && !p->final_child);
    assert(p->count > 0 && p->count <= PAYLOAD / 9);
    assert(def != NULL && key != NULL && record_id != 0);
    assert(right != NULL && right != p);
    assert(isam_index_def_get_key_len(def) > 0);
    assert(isam_index_def_get_key_len(def) <= 240);
    assert(p->count <= PAYLOAD / (isam_index_def_get_key_len(def) + 8));

    size_t pos;
    bool equal;
    if (!locate(p, def, key, ISAM_BOUND_PAIR, record_id, &pos, &equal))
        return failure;

    if (equal)
        return fail(EEXIST);

    struct isam_node_entry entry = {key, record_id, 0};
    if (pos == p->count) {
        right->level = 0;
        right->final_child = 0;
        right->count = 1;
        right->entries[0] = entry;
        return success;
    }

    split_at(p, pos, entry, right);
    return success;
}

status_t isam_leaf_remove(struct isam_node *p, const struct isam_index_def *def,
    const unsigned char *key, uint64_t record_id)
{
    assert(p != NULL && !p->level && !p->final_child);
    assert(p->count <= PAYLOAD / 9);
    assert(def != NULL && key != NULL && record_id);

    size_t pos;
    bool equal;
    if (!locate(p, def, key, ISAM_BOUND_PAIR, record_id, &pos, &equal))
        return failure;

    if (!equal || p->entries[pos].record_id != record_id)
        return fail(ENOENT);

    remove_at(p, pos);
    return success;
}

/* One buffer suffices because no key pointer survives a page read. */
static status_t read_node(const struct isam_tree *p, uint64_t page,
    int level, unsigned char *buf, struct isam_node *node, off_t *offset)
{
    assert(p != NULL && p->ops != NULL && p->fd >= 0);
    assert(p->schema != NULL && p->npages > 0);
    assert(p->index_id >= 1 && p->index_id <= ISAM_MAX_INDEXES);
    assert(level >= -1 && level < UINT8_MAX);
    assert(buf != NULL && node != NULL && offset != NULL);

    if (page < ISAM_FIRST_DYNAMIC || page >= p->npages)
        return fail(EIO);

    if (__builtin_mul_overflow(page, ISAM_IDX_PAGE_SIZE, offset))
        return fail(EOVERFLOW);

    if (!isam_io_read_exact(p->ops, p->fd, *offset, buf, ISAM_IDX_PAGE_SIZE))
        return failure;

    if (!isam_node_decode(p->schema, p->index_id, buf, ISAM_IDX_PAGE_SIZE, node))
        return failure;

    if (level < 0 ? !node->count : node->level != level)
        return fail(EIO);

    return isam_node_check_order(node, isam_schema_get_index(p->schema, p->index_id));
}

struct tree_check {
    int dat_fd;
    uint64_t entries;
    const struct isam_tree *tree;
    const struct isam_index_def *def;
    struct isam_bitset *pages;
    uint64_t nslots;
    uint64_t last_id;
    unsigned char last_key[240];
    unsigned char buf[ISAM_IDX_PAGE_SIZE];
    struct isam_node node;
};

static status_t check_record_key(const struct tree_check *p,
    const struct isam_node_entry *entry)
{
    assert(p != NULL && p->dat_fd >= 0 && p->def != NULL);
    assert(entry != NULL && entry->record_id > 0);

    const struct isam_io_ops *ops = p->tree->ops;
    size_t len = isam_schema_get_min_len(p->tree->schema);
    off_t offset;
    if (!isam_dat_slot_offset(entry->record_id, len, &offset))
        return failure;

    unsigned char state;
    if (!isam_io_read_exact(ops, p->dat_fd, offset, &state, 1))
        return failure;

    if (state != ISAM_DAT_SLOT_LIVE)
        return fail(EIO);

    const unsigned char *key = entry->key;
    for (size_t i = 0; i < isam_index_def_get_nparts(p->def); i++) {
        const struct isam_key_part *part = isam_index_def_get_part(p->def, i);
        unsigned char bytes[240];
        assert(part->part_len <= sizeof bytes);

        off_t pos;
        if (__builtin_add_overflow(offset + 1, part->record_offset, &pos))
            return fail(EOVERFLOW);

        if (!isam_io_read_exact(ops, p->dat_fd, pos, bytes, part->part_len))
            return failure;

        if (memcmp(bytes, key, part->part_len))
            return fail(EIO);

        key += part->part_len;
    }

    return success;
}

static status_t check_leaf(struct tree_check *p)
{
    assert(p != NULL && p->def != NULL);
    assert(!p->node.level && p->node.count);

    const struct isam_node_entry *entries = p->node.entries;
    if (p->last_id) {
        int result;
        if (!entry_compare(p->def, entries, p->last_key, p->last_id, &result))
            return failure;

        if (result <= 0)
            return fail(EIO);
    }

    for (size_t i = 0; i < p->node.count; i++) {
        if (entries[i].record_id > p->nslots)
            return fail(EIO);

        if (p->dat_fd >= 0 && !check_record_key(p, &entries[i]))
            return failure;

        p->entries++;
    }

    const struct isam_node_entry *last = &entries[p->node.count - 1];
    memcpy(p->last_key, last->key, isam_index_def_get_key_len(p->def));
    p->last_id = last->record_id;
    return success;
}

static status_t check_subtree(struct tree_check *p, uint64_t page, int level)
{
    assert(p != NULL && p->tree != NULL && p->pages != NULL);
    assert(p->def != NULL && level >= -1 && level < UINT8_MAX);

    struct isam_node *node = &p->node;
    off_t offset;
    if (!isam_bitset_mark(p->pages, page) ||
        !read_node(p->tree, page, level, p->buf, node, &offset))
        return failure;

    if (!node->level)
        return check_leaf(p);

    int child_level = node->level - 1;
    size_t count = node->count;
    for (size_t i = 0; i < count; i++) {
        if (!check_subtree(p, node->entries[i].child_id, child_level))
            return failure;

        /* The child reused both the decoded node and its key bytes. */
        if (!read_node(p->tree, page, level, p->buf, node, &offset))
            return failure;

        if (node->count != count || node->level != child_level + 1)
            return fail(EIO);

        const struct isam_node_entry *e = &node->entries[i];
        if (memcmp(e->key, p->last_key, isam_index_def_get_key_len(p->def)) ||
            (e->record_id && e->record_id != p->last_id))
            return fail(EIO);
    }

    return check_subtree(p, node->final_child, child_level);
}

status_t isam_tree_check_data(const struct isam_tree *p, uint64_t nslots,
    struct isam_bitset *pages, int dat_fd, uint64_t live)
{
    assert(p != NULL && p->ops != NULL && p->ops->read_at != NULL);
    assert(p->fd >= 0 && p->npages > 0 && p->schema != NULL);
    assert(p->index_id >= 1 && p->index_id <= ISAM_MAX_INDEXES);
    assert(pages != NULL);

    const struct isam_index_def *def = isam_schema_get_index(p->schema, p->index_id);
    assert(def != NULL && isam_index_def_get_key_len(def) > 0);

    if (!p->root)
        return success;

    struct tree_check check = {
        .dat_fd = dat_fd, .tree = p, .def = def, .pages = pages, .nslots = nslots
    };

    if (!check_subtree(&check, p->root, -1))
        return failure;

    if (dat_fd >= 0 && check.entries != live)
        return fail(EIO);

    return success;
}

status_t isam_tree_check(const struct isam_tree *p, uint64_t nslots,
    struct isam_bitset *pages)
{
    assert(p != NULL && pages != NULL);

    return isam_tree_check_data(p, nslots, pages, -1, 0);
}

status_t isam_tree_lookup(const struct isam_tree *p, const unsigned char *key,
    enum isam_seek seek, uint64_t *out_record_id)
{
    assert(p != NULL && key != NULL && out_record_id != NULL);

    return isam_tree_select(p, key, seek, NULL, NULL, out_record_id);
}

status_t isam_tree_select(const struct isam_tree *p, const unsigned char *key,
    enum isam_seek seek, const struct isam_index_def *prefix,
    unsigned char *match, uint64_t *out_record_id)
{
    assert(p != NULL && p->ops != NULL && p->ops->read_at != NULL);
    assert(p->fd >= 0 && p->npages > 0);
    assert(p->schema != NULL);
    assert(p->index_id >= 1 && p->index_id <= ISAM_MAX_INDEXES);
    assert(out_record_id != NULL);
    assert(key != NULL || seek == ISAM_SEEK_GE || seek == ISAM_SEEK_LE);
    assert(seek == ISAM_SEEK_EQ || seek == ISAM_SEEK_GE || seek == ISAM_SEEK_GT ||
        seek == ISAM_SEEK_LT || seek == ISAM_SEEK_LE);

    const struct isam_index_def *def = isam_schema_get_index(p->schema, p->index_id);
    assert(def != NULL && isam_index_def_get_key_len(def) > 0);

    assert(!prefix || (key && isam_index_def_get_key_len(prefix) <
        isam_index_def_get_key_len(def)));

    const struct isam_index_def *search = prefix ? prefix : def;
    if (isam_index_def_get_key_len(def) > 240)
        return fail(E2BIG);

    if (!p->root)
        return fail(ENOENT);

    enum isam_bound bound = seek == ISAM_SEEK_GT || seek == ISAM_SEEK_LE
        ? ISAM_BOUND_UPPER : ISAM_BOUND_LOWER;
    bool predecessor = seek == ISAM_SEEK_LT || seek == ISAM_SEEK_LE;
    unsigned char buf[ISAM_IDX_PAGE_SIZE];
    struct isam_node node;
    uint64_t page = p->root, previous = 0;
    int level = -1, previous_level = -1;
    bool rightmost = !key && predecessor;
    for (;;) {
        off_t offset;
        if (!read_node(p, page, level, buf, &node, &offset))
            return failure;

        size_t pos = !key && !rightmost ? 0 : node.count;
        bool equal;
        if (key && !rightmost &&
            !locate(&node, search, key, bound, 0, &pos, &equal))
            return failure;

        if (node.level) {
            level = node.level - 1;
            if (predecessor && !rightmost && pos) {
                previous = node.entries[pos - 1].child_id;
                previous_level = level;
            }

            page = pos == node.count ? node.final_child : node.entries[pos].child_id;
            continue;
        }

        if (predecessor && !pos) {
            if (!previous)
                return fail(ENOENT);

            /* The closest skipped subtree holds the predecessor. */
            page = previous;
            level = previous_level;
            rightmost = true;
            continue;
        }

        if (predecessor)
            pos--;

        if (pos == node.count)
            return fail(ENOENT);

        if (seek == ISAM_SEEK_EQ) {
            int cmp;
            if (!entry_compare(search, &node.entries[pos], key, 0, &cmp))
                return failure;

            if (cmp)
                return fail(ENOENT);
        }

        if (match)
            memcpy(match, node.entries[pos].key, isam_index_def_get_key_len(def));

        *out_record_id = node.entries[pos].record_id;
        return success;
    }
}

status_t isam_insert_start(struct isam_split *p, const struct isam_tree *tree,
    const unsigned char *key, uint64_t record_id, unsigned char *leaf)
{
    assert(p != NULL && tree != NULL && tree->ops != NULL);
    assert(tree->ops->read_at != NULL && tree->fd >= 0 && tree->npages > 0);
    assert(tree->schema != NULL);
    assert(tree->index_id >= 1 && tree->index_id <= ISAM_MAX_INDEXES);
    assert(key != NULL && record_id != 0 && leaf != NULL);

    const struct isam_index_def *def = isam_schema_get_index(tree->schema,
        tree->index_id);
    assert(def != NULL && isam_index_def_get_key_len(def) > 0);

    size_t k = isam_index_def_get_key_len(def);
    if (k > sizeof p->key)
        return fail(E2BIG);

    if (!tree->root)
        return fail(ENOTSUP);

    unsigned char buf[ISAM_IDX_PAGE_SIZE];
    struct isam_node node;
    uint64_t page = tree->root;
    int level = -1;
    bool bounded = false;
    for (;;) {
        off_t offset;
        if (!read_node(tree, page, level, buf, &node, &offset))
            return failure;

        if (level < 0) {
            p->height = node.level + 1;
            p->splits = p->height;
        }

        struct layout l;
        if (!layout(def, node.level, &l))
            return failure;

        /* The deepest non-full parent absorbs the last promotion. */
        if (node.count < PAYLOAD / l.stride)
            p->splits = node.level;

        size_t pos;
        bool equal;
        if (!locate(&node, def, key, ISAM_BOUND_PAIR, record_id, &pos, &equal))
            return failure;

        p->path[node.level] = (struct isam_path_entry){ page, pos };
        if (!node.level) {
            if (equal)
                return fail(EEXIST);

            /* A bounded subtree already contains its exact maximum. */
            if (bounded && pos == node.count)
                return fail(EIO);

            break;
        }

        if (pos < node.count)
            bounded = true;

        page = pos == node.count ? node.final_child : node.entries[pos].child_id;
        level = node.level - 1;
    }

    if (!p->splits) {
        insert_at(&node, p->path[0].pos,
            (struct isam_node_entry){key, record_id, 0});
        return isam_node_encode(tree->schema, tree->index_id, &node,
            leaf, ISAM_IDX_PAGE_SIZE);
    }

    if (p->splits > UINT8_MAX)
        return fail(EOVERFLOW);

    p->tree = tree;
    p->sequential = p->path[0].pos == node.count;
    p->level = 0;
    p->record_id = record_id;
    p->new_child = 0;
    memcpy(p->key, key, k);
    return success;
}

status_t isam_split_next(struct isam_split *p, uint64_t sibling,
    unsigned char *left, unsigned char *right)
{
    assert(p != NULL && p->tree != NULL);
    assert(p->height && p->height <= UINT8_MAX + 1);
    assert(p->splits && p->splits <= p->height);
    assert(p->level < p->height && p->level <= p->splits);
    assert((p->level != 0) == (p->new_child != 0));
    assert((sibling != 0) == (p->level < p->splits));
    assert(!sibling || (sibling != p->path[p->level].page &&
        sibling != p->new_child));
    assert(left != NULL && left != right && (right != NULL) == (sibling != 0));

    const struct isam_tree *tree = p->tree;
    const struct isam_index_def *def = isam_schema_get_index(tree->schema,
        tree->index_id);
    struct isam_path_entry step = p->path[p->level];
    struct isam_node node, other;
    unsigned char buf[ISAM_IDX_PAGE_SIZE];
    off_t offset;
    int level = p->level + 1 == p->height ? -1 : (int)p->level;
    if (!read_node(tree, step.page, level, buf, &node, &offset))
        return failure;

    struct layout l;
    if (!layout(def, node.level, &l))
        return failure;

    if (node.level != p->level || step.pos > node.count ||
        (p->sequential && step.pos != node.count) ||
        (node.count == PAYLOAD / l.stride) != (sibling != 0))
        return fail(EIO);

    struct isam_node_entry up;
    if (node.level) {
        struct isam_node_entry sep = {
            p->key, p->record_id, p->path[p->level - 1].page
        };
        if (!sibling) {
            if (!isam_branch_insert(&node, def, step.pos, sep, p->new_child))
                return failure;

            if (!isam_node_encode(tree->schema, tree->index_id, &node,
                left, sizeof buf))
                return failure;

            p->new_child = 0;
            p->level++;
            return success;
        }

        if (p->sequential) {
            if (!check_separator(&node, def, step.pos, sep))
                return failure;

            /* The old final child still defines the subtree maximum. */
            other.level = node.level;
            other.count = 0;
            other.final_child = p->new_child;
            up = sep;
        } else if (!isam_branch_split(&node, def, step.pos, sep,
            p->new_child, &other, &up))
            return failure;

    } else {
        if (!isam_leaf_split(&node, def, p->key, p->record_id, &other))
            return failure;

        up = node.entries[node.count - 1];
        if (isam_index_def_get_flags(def) == ISAM_INDEX_UNIQUE)
            up.record_id = 0;
    }

    if (!isam_node_encode(tree->schema, tree->index_id, &node, left, sizeof buf) ||
        !isam_node_encode(tree->schema, tree->index_id, &other, right, sizeof buf))
        return failure;

    /* The promoted entry can itself be the incoming separator. */
    memmove(p->key, up.key, l.key_len);
    p->record_id = up.record_id;
    p->new_child = sibling;
    p->level++;
    return success;
}

/* IDs come from a checked path or a successful page allocation. */
static status_t write_node(const struct isam_tree *p, uint64_t page,
    const unsigned char *buf)
{
    assert(p != NULL && p->ops != NULL && p->fd >= 0);
    assert(page && buf != NULL);

    off_t offset;
    if (__builtin_mul_overflow(page, ISAM_IDX_PAGE_SIZE, &offset))
        return fail(EOVERFLOW);

    return isam_io_write_exact(p->ops, p->fd, offset, buf, ISAM_IDX_PAGE_SIZE);
}

/* A first leaf and a new internal root both start with one entry. */
static status_t publish_root(const struct isam_tree *p, uint64_t page,
    uint8_t level, const unsigned char *key, uint64_t record_id,
    uint64_t right)
{
    assert(p != NULL && p->schema != NULL && p->ops != NULL && p->fd >= 0);
    assert(p->index_id >= 1 && p->index_id <= ISAM_MAX_INDEXES);
    assert(page && key != NULL && page != p->root && page != right);
    assert((level != 0) == (p->root != 0) && (level != 0) == (right != 0));
    assert(level || record_id);

    struct isam_node root = {
        .level = level, .count = 1, .final_child = right,
        .entries = { {key, record_id, p->root} }
    };
    unsigned char buf[ISAM_IDX_PAGE_SIZE];
    if (!isam_node_encode(p->schema, p->index_id, &root, buf, sizeof buf) ||
        !write_node(p, page, buf))
        return failure;

    return isam_idx_set_root(p->ops, p->fd, p->index_id, page);
}

status_t isam_tree_read(const struct isam_io_ops *ops, int fd,
    const struct isam_schema *schema, uint32_t index_id, struct isam_tree *out)
{
    assert(ops != NULL && ops->read_at != NULL && ops->get_size != NULL);
    assert(fd >= 0 && schema != NULL && out != NULL);
    assert(index_id >= 1 && index_id <= ISAM_MAX_INDEXES);

    const struct isam_index_def *def = isam_schema_get_index(schema, index_id);
    assert(def != NULL && isam_index_def_get_key_len(def) > 0);

    if (isam_index_def_get_key_len(def) > 240)
        return fail(E2BIG);

    struct isam_idx_header header;
    uint64_t npages;
    if (!isam_idx_read_metadata(ops, fd, &header, &npages))
        return failure;

    if (header.record_len != isam_schema_get_min_len(schema))
        return fail(EIO);

    *out = (struct isam_tree){
        ops, fd, schema, index_id, npages, header.roots[index_id - 1]
    };
    return success;
}

status_t isam_tree_insert(const struct isam_io_ops *ops, int fd,
    const struct isam_schema *schema, uint32_t index_id,
    const unsigned char *key, uint64_t record_id)
{
    assert(ops != NULL && ops->read_at != NULL && ops->write_at != NULL);
    assert(ops->get_size != NULL && fd >= 0 && schema != NULL);
    assert(index_id >= 1 && index_id <= ISAM_MAX_INDEXES);
    assert(key != NULL && record_id);

    struct isam_tree tree;
    if (!isam_tree_read(ops, fd, schema, index_id, &tree))
        return failure;

    uint64_t root;
    if (!tree.root) {
        if (!isam_idx_page_alloc(ops, fd, &root))
            return failure;

        return publish_root(&tree, root, 0, key, record_id, 0);
    }

    unsigned char left[ISAM_IDX_PAGE_SIZE], right[ISAM_IDX_PAGE_SIZE];
    struct isam_split s;
    if (!isam_insert_start(&s, &tree, key, record_id, left))
        return failure;

    if (!s.splits)
        return write_node(&tree, s.path[0].page, left);

    /* Reserve all new pages before changing any live node. */
    uint64_t siblings[UINT8_MAX];
    for (size_t i = 0; i < s.splits; i++) {
        if (!isam_idx_page_alloc(ops, fd, &siblings[i]))
            return failure;
    }

    if (s.splits == s.height && !isam_idx_page_alloc(ops, fd, &root))
        return failure;

    for (size_t i = 0; i < s.splits; i++) {
        if (!isam_split_next(&s, siblings[i], left, right) ||
            !write_node(&tree, siblings[i], right) ||
            (!s.sequential && !write_node(&tree, s.path[i].page, left)))
            return failure;
    }

    if (s.splits == s.height)
        return publish_root(&tree, root, (uint8_t)s.height, s.key,
            s.record_id, s.new_child);

    if (!isam_split_next(&s, 0, left, NULL))
        return failure;

    return write_node(&tree, s.path[s.splits].page, left);
}

/* Check the links retained after removal or root contraction.
 * The surviving siblings need not have been read on descent. */
static status_t check_children(const struct isam_tree *p, uint64_t page,
    const struct isam_node *node, uint64_t retired)
{
    assert(p != NULL && page && page < p->npages);
    assert(node != NULL && node->level && node->final_child);
    assert(node->count <= PAYLOAD / 9 && retired && retired < p->npages);

    for (size_t i = 0; i <= node->count; i++) {
        uint64_t id = i == node->count ? node->final_child
            : node->entries[i].child_id;
        if (id < ISAM_FIRST_DYNAMIC || id >= p->npages || id == page ||
            id == p->root || id == retired)
            return fail(EIO);
    }

    return success;
}

/* The old root has lost its last entry or its last separator.
 * Follow the surviving child to the first legal root. Keep the
 * removed path and the skipped one-child nodes until publication. */
static status_t contract_root(const struct isam_tree *p, const uint64_t *path,
    struct isam_node *node, unsigned char *buf)
{
    assert(p != NULL && p->ops != NULL && p->root);
    assert(path != NULL && node != NULL && buf != NULL);
    assert(!node->count && path[node->level] == p->root);
    assert((node->level != 0) == (node->final_child != 0));

    uint64_t skipped[UINT8_MAX];
    size_t count = 0;
    size_t retired = (size_t)node->level + 1;
    uint64_t root = node->final_child;
    while (root) {
        assert(node->level > 0);

        int level = node->level - 1;
        if (root == path[level])
            return fail(EIO);

        off_t offset;
        if (!read_node(p, root, level, buf, node, &offset))
            return failure;

        if (node->level && !check_children(p, root, node, path[level - 1]))
            return failure;

        if (node->count)
            break;

        assert(node->level && node->final_child && count < UINT8_MAX);

        skipped[count++] = root;
        root = node->final_child;
    }

    if (!isam_idx_set_root(p->ops, p->fd, p->index_id, root))
        return failure;

    while (retired) {
        retired--;
        if (!isam_idx_page_release(p->ops, p->fd, path[retired]))
            return failure;
    }

    for (size_t i = 0; i < count; i++) {
        if (!isam_idx_page_release(p->ops, p->fd, skipped[i]))
            return failure;
    }

    return success;
}

status_t isam_tree_remove(const struct isam_io_ops *ops, int fd,
    const struct isam_schema *schema, uint32_t index_id,
    const unsigned char *key, uint64_t record_id)
{
    assert(ops != NULL && ops->read_at != NULL && ops->write_at != NULL);
    assert(ops->get_size != NULL && fd >= 0 && schema != NULL);
    assert(index_id >= 1 && index_id <= ISAM_MAX_INDEXES);
    assert(key != NULL && record_id);

    struct isam_tree tree;
    if (!isam_tree_read(ops, fd, schema, index_id, &tree))
        return failure;

    if (!tree.root)
        return fail(ENOENT);

    const struct isam_index_def *def = isam_schema_get_index(schema, index_id);
    unsigned char buffers[2][ISAM_IDX_PAGE_SIZE];
    unsigned char *buf = buffers[0], *saved = buffers[1];
    struct isam_path_entry bound = {0};
    struct isam_node_entry sep = {0};
    struct isam_node node;
    uint64_t page = tree.root;
    uint64_t path[UINT8_MAX + 1];
    uint8_t detach = 0;
    size_t child_pos = 0;
    int level = -1;
    size_t pos;
    bool equal;
    for (;;) {
        off_t offset;
        if (!read_node(&tree, page, level, buf, &node, &offset) ||
            !locate(&node, def, key, ISAM_BOUND_PAIR, record_id, &pos, &equal))
            return failure;

        path[node.level] = page;
        if (!node.level)
            break;

        if (node.count) {
            detach = node.level;
            child_pos = pos;
        }

        level = node.level - 1;
        if (pos == node.count) {
            page = node.final_child;
            continue;
        }

        /* Keep the deepest bounded edge and its borrowed key alive.
         * All subsequent final edges share that subtree maximum. */
        bound = (struct isam_path_entry){ page, pos };
        sep = node.entries[pos];
        page = sep.child_id;
        unsigned char *tmp = saved;
        saved = buf;
        buf = tmp;
    }

    const struct isam_node_entry *last = &node.entries[node.count - 1];
    if (bound.page && (memcmp(sep.key, last->key, isam_index_def_get_key_len(def)) ||
        (sep.record_id && sep.record_id != last->record_id)))
        return fail(EIO);

    if (!equal || node.entries[pos].record_id != record_id)
        return fail(ENOENT);

    unsigned char changed[ISAM_IDX_PAGE_SIZE], branch[ISAM_IDX_PAGE_SIZE];
    struct isam_node_entry maximum = {0};
    if (node.count > 1 || !detach) {
        remove_at(&node, pos);
        if (!node.count)
            return contract_root(&tree, path, &node, buf);

        if (pos == node.count)
            maximum = node.entries[node.count - 1];

        detach = 0;
    } else {
        /* Every node below the deepest fork loses its only child
         * or entry. Detach the entire chain with one removal. */
        page = path[detach];
        off_t offset;
        if (!read_node(&tree, page, page == tree.root ? -1 : detach,
            buf, &node, &offset))
            return failure;

        if (node.level != detach || !node.count || child_pos > node.count ||
            (child_pos < node.count) != (bound.page == page))
            return fail(EIO);

        uint64_t child = path[detach - 1];
        if (!isam_branch_remove(&node, child_pos, child, &maximum))
            return failure;

        if (!check_children(&tree, page, &node, child))
            return failure;

        if (page == tree.root && !node.count)
            return contract_root(&tree, path, &node, buf);
    }

    if (!isam_node_encode(schema, index_id, &node, changed, sizeof changed))
        return failure;

    /* A new maximum borrows its bytes from buf. Only a final
     * child can pass a changed maximum to a higher bound. */
    if (bound.page && maximum.key) {
        sep.key = maximum.key;
        if (sep.record_id)
            sep.record_id = maximum.record_id;

        if (!isam_node_decode(schema, index_id, saved, ISAM_IDX_PAGE_SIZE, &node) ||
            !isam_branch_lower(&node, def, bound.pos, sep) ||
            !isam_node_encode(schema, index_id, &node, branch, sizeof branch))
            return failure;
    }

    if (!write_node(&tree, page, changed))
        return failure;

    if (bound.page && maximum.key && !write_node(&tree, bound.page, branch))
        return failure;

    while (detach) {
        detach--;
        if (!isam_idx_page_release(ops, fd, path[detach]))
            return failure;
    }

    return success;
}
