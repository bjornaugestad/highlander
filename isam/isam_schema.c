#include "isam.h"
#include "isam_codec.h"
#include "isam_key.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

struct isam_schema {
    size_t min_len;
    size_t max_len;
    struct isam_index_def *indexes[ISAM_MAX_INDEXES + 1];
};

static struct isam_index_def *isam_index_def_new(enum isam_index_flags flags)
{
    assert(flags == ISAM_INDEX_UNIQUE || flags == ISAM_INDEX_DUPLICATES);

    struct isam_index_def *p = calloc(1, sizeof *p);
    if (p == NULL)
        return NULL;

    p->flags = flags;
    return p;
}

struct isam_schema *isam_schema_new(size_t min_len, size_t max_len)
{
    assert(min_len <= max_len);

    struct isam_schema *p = calloc(1, sizeof *p);
    if (p == NULL)
        return NULL;

    p->min_len = min_len;
    p->max_len = max_len;
    return p;
}

void isam_schema_free(struct isam_schema *p)
{
    if (p == NULL)
        return;

    for (size_t i = ISAM_INDEX_PRIMARY; i <= ISAM_MAX_INDEXES; i++)
        free(p->indexes[i]);

    free(p);
}

size_t isam_schema_get_min_len(const struct isam_schema *p)
{
    assert(p != NULL);

    return p->min_len;
}

size_t isam_schema_get_max_len(const struct isam_schema *p)
{
    assert(p != NULL);

    return p->max_len;
}

static status_t add_index_at(struct isam_schema *p, uint32_t id,
    enum isam_index_flags flags)
{
    assert(p != NULL);
    assert(id >= ISAM_INDEX_PRIMARY && id <= ISAM_MAX_INDEXES);
    assert(flags == ISAM_INDEX_UNIQUE || flags == ISAM_INDEX_DUPLICATES);

    if (p->indexes[id] != NULL)
        return fail(EEXIST);

    p->indexes[id] = isam_index_def_new(flags);
    return p->indexes[id] ? success : failure;
}

status_t isam_schema_add_primary(struct isam_schema *p,
    enum isam_index_flags flags)
{
    assert(p != NULL);
    assert(flags == ISAM_INDEX_UNIQUE || flags == ISAM_INDEX_DUPLICATES);

    return add_index_at(p, ISAM_INDEX_PRIMARY, flags);
}

status_t isam_schema_add_index(
    struct isam_schema *p,
    enum isam_index_flags flags,
    uint32_t *out_index_id)
{
    assert(p != NULL);
    assert(flags == ISAM_INDEX_UNIQUE || flags == ISAM_INDEX_DUPLICATES);
    assert(out_index_id != NULL);

    for (uint32_t i = ISAM_INDEX_PRIMARY + 1;
        i <= ISAM_MAX_INDEXES; i++) {
        if (p->indexes[i] != NULL)
            continue;

        if (!add_index_at(p, i, flags))
            return failure;

        *out_index_id = i;
        return success;
    }

    return fail(ENOSPC);
}

status_t isam_schema_add_index_part(
    struct isam_schema *p,
    uint32_t index_id,
    uint64_t record_offset,
    size_t part_len,
    enum isam_key_flags key_type)
{
    assert(p != NULL);
    assert(index_id >= ISAM_INDEX_PRIMARY);
    assert(index_id <= ISAM_MAX_INDEXES);
    assert(p->indexes[index_id] != NULL);
    assert(part_len > 0);
    assert(record_offset <= p->min_len);
    assert(part_len <= p->min_len - record_offset);

    const uint32_t mask = ISAM_KEY_BIG_ENDIAN | ISAM_KEY_LITTLE_ENDIAN;
    const uint32_t type = key_type & ~(mask | ISAM_KEY_DESCENDING);
    uint32_t order = key_type & mask;
    assert(order != mask);
    assert(type != ISAM_KEY_BYTES || order == 0);
    assert(type == ISAM_KEY_BYTES || type == ISAM_KEY_UINT ||
        type == ISAM_KEY_SINT);
    assert(type == ISAM_KEY_BYTES || part_len == 1 || part_len == 2 ||
        part_len == 4 || part_len == 8);

    if (type != ISAM_KEY_BYTES && order == 0)
        order = ISAM_NATIVE_ORDER;

    struct isam_index_def *index = p->indexes[index_id];
    assert(index->nparts <= ISAM_MAX_KEY_PARTS);

    if (index->nparts == ISAM_MAX_KEY_PARTS)
        return fail(ENOSPC);

    if (part_len > SIZE_MAX - index->key_len)
        return fail(EOVERFLOW);

    index->parts[index->nparts] = (struct isam_key_part){
        .record_offset = record_offset,
        .part_len = part_len,
        .key_type = type,
        .descending = (key_type & ISAM_KEY_DESCENDING) != 0,
        .byte_order = order
    };
    index->nparts++;
    index->key_len += part_len;
    return success;
}

status_t isam_schema_add_specs(struct isam_schema *p,
    const struct isam_index_spec *indexes)
{
    assert(p != NULL);
    assert(indexes != NULL);

    for (uint32_t id = 0; id <= ISAM_MAX_INDEXES; id++) {
        const struct isam_index_spec *index = &indexes[id];
        if (id == ISAM_INDEX_PHYSICAL && index->flags)
            return fail(EINVAL);

        if (index->flags && !add_index_at(p, id, index->flags))
            return failure;

        for (size_t i = 0; i < ISAM_MAX_KEY_PARTS; i++) {
            const struct isam_key_part *part = &index->parts[i];
            if (!part->part_len) {
                if (part->record_offset || part->key_type ||
                    part->descending || part->byte_order)
                    return fail(EINVAL);

                continue;
            }

            if (!index->flags || i != p->indexes[id]->nparts)
                return fail(EINVAL);

            assert(part->key_type == ISAM_KEY_BYTES ||
                part->key_type == ISAM_KEY_UINT || part->key_type == ISAM_KEY_SINT);
            assert(part->byte_order == 0 || part->byte_order == ISAM_KEY_BIG_ENDIAN ||
                part->byte_order == ISAM_KEY_LITTLE_ENDIAN);

            uint32_t type = part->key_type | part->byte_order;
            if (part->descending)
                type |= ISAM_KEY_DESCENDING;

            if (!isam_schema_add_index_part(p, id, part->record_offset,
                part->part_len, type))
                return failure;
        }
    }

    return success;
}

const struct isam_index_def *isam_schema_get_index(
    const struct isam_schema *p,
    uint32_t index_id)
{
    assert(p != NULL);
    assert(index_id >= ISAM_INDEX_PRIMARY);
    assert(index_id <= ISAM_MAX_INDEXES);

    return p->indexes[index_id];
}

size_t isam_index_def_get_nparts(const struct isam_index_def *p)
{
    assert(p != NULL);
    assert(p->nparts <= ISAM_MAX_KEY_PARTS);

    return p->nparts;
}

const struct isam_key_part *isam_index_def_get_part(
    const struct isam_index_def *p,
    size_t part_id)
{
    assert(p != NULL);
    assert(p->nparts <= ISAM_MAX_KEY_PARTS);
    assert(part_id < p->nparts);

    return &p->parts[part_id];
}

enum isam_index_flags isam_index_def_get_flags(
    const struct isam_index_def *p)
{
    assert(p != NULL);

    return p->flags;
}

size_t isam_index_def_get_key_len(const struct isam_index_def *p)
{
    assert(p != NULL);
    assert(p->nparts <= ISAM_MAX_KEY_PARTS);
    assert((p->nparts == 0) == (p->key_len == 0));

    return p->key_len;
}

status_t isam_key_prefix(const struct isam_index_def *p, size_t len,
    struct isam_index_def *out)
{
    assert(p != NULL && out != NULL && p != out);
    assert(len > 0 && len < p->key_len);

    size_t remaining = len;
    for (size_t i = 0; i < p->nparts; i++) {
        const struct isam_key_part *part = &p->parts[i];
        if (remaining > part->part_len) {
            remaining -= part->part_len;
            continue;
        }

        if (remaining < part->part_len && part->key_type != ISAM_KEY_BYTES)
            return fail(ENOTSUP);

        *out = *p;
        out->nparts = i + 1;
        out->parts[i].part_len = remaining;
        out->key_len = len;
        return success;
    }

    return fail(EINVAL);
}

status_t isam_key_extract(const struct isam_index_def *p,
    const void *src, size_t srclen, void *dest, size_t destsize)
{
    assert(p != NULL);
    assert(p->nparts <= ISAM_MAX_KEY_PARTS);
    assert(src != NULL && dest != NULL);
    assert(src != dest);

    if (p->nparts == 0)
        return fail(EINVAL);

    if (destsize < p->key_len)
        return fail(ENOBUFS);

    /* Check every range before publishing the first byte. */
    for (size_t i = 0; i < p->nparts; i++) {
        const struct isam_key_part *part = &p->parts[i];
        if (part->record_offset > srclen ||
            part->part_len > srclen - part->record_offset)
            return fail(EINVAL);
    }

    const unsigned char *record = src;
    unsigned char *key = dest;
    size_t offset = 0;
    for (size_t i = 0; i < p->nparts; i++) {
        const struct isam_key_part *part = &p->parts[i];
        assert(offset < p->key_len);
        assert(part->part_len <= p->key_len - offset);

        memcpy(key + offset, record + part->record_offset, part->part_len);
        offset += part->part_len;
    }

    assert(offset == p->key_len);

    return success;
}

/* DEF-1. Offsets are relative to the slot or to the current part. */
enum { DEF_HEADER = 32, DEF_PART = 24 };

_Static_assert(ISAM_MAX_INDEXES == 64 && ISAM_MAX_KEY_PARTS == 16,
    "DEF-1 schema limits");
_Static_assert(DEF_HEADER + ISAM_MAX_KEY_PARTS * DEF_PART == ISAM_DEF_SIZE,
    "DEF-1 slot size");

status_t isam_def_encode(const struct isam_schema *schema, uint32_t id,
    unsigned char *buf)
{
    assert(schema != NULL && buf != NULL);
    assert(id >= ISAM_INDEX_PRIMARY && id <= ISAM_MAX_INDEXES);

    const struct isam_index_def *index = schema->indexes[id];
    if (index != NULL && index->nparts == 0)
        return fail(EINVAL);

    memset(buf, 0, ISAM_DEF_SIZE);
    if (index == NULL)
        return success;

    assert(index->nparts <= ISAM_MAX_KEY_PARTS);

    isam_encode_uint(buf, 4, id);
    isam_encode_uint(buf + 4, 4, index->flags);
    isam_encode_uint(buf + 8, 4, index->nparts);
    for (size_t i = 0; i < index->nparts; i++) {
        const struct isam_key_part *part = &index->parts[i];
        unsigned char *dest = buf + DEF_HEADER + i * DEF_PART;
        assert(part->byte_order <= UINT8_MAX);

        isam_encode_uint(dest, 8, part->record_offset);
        isam_encode_uint(dest + 8, 8, part->part_len);
        isam_encode_uint(dest + 16, 4, part->key_type);
        dest[20] = (unsigned char)part->byte_order;
        dest[21] = part->descending;
    }

    return success;
}

static status_t decode_part(struct isam_key_part *part,
    const unsigned char *src, size_t min_len)
{
    assert(part != NULL && src != NULL);

    uint64_t offset = isam_decode_uint(src, 8);
    uint64_t len = isam_decode_uint(src + 8, 8);
    uint32_t type = (uint32_t)isam_decode_uint(src + 16, 4);
    uint32_t order = src[20];
    if (offset > min_len || len == 0 || len > min_len - offset ||
        src[21] > 1 || !isam_all_zero(src + 22, 2))
        return fail(EIO);

    if (type == ISAM_KEY_BYTES) {
        if (order != 0)
            return fail(EIO);

    } else {
        if (type != ISAM_KEY_UINT && type != ISAM_KEY_SINT)
            return fail(EIO);

        if (len != 1 && len != 2 && len != 4 && len != 8)
            return fail(EIO);

        if (order != ISAM_KEY_BIG_ENDIAN && order != ISAM_KEY_LITTLE_ENDIAN)
            return fail(EIO);

    }

    *part = (struct isam_key_part){
        .record_offset = offset,
        .part_len = (size_t)len,
        .key_type = type,
        .byte_order = order,
        .descending = src[21] != 0
    };
    return success;
}

status_t isam_def_decode(struct isam_schema *schema, uint32_t id,
    const unsigned char *buf)
{
    assert(schema != NULL && buf != NULL);
    assert(id >= ISAM_INDEX_PRIMARY && id <= ISAM_MAX_INDEXES);
    assert(schema->indexes[id] == NULL);

    if (isam_all_zero(buf, ISAM_DEF_SIZE))
        return success;

    uint32_t flags = (uint32_t)isam_decode_uint(buf + 4, 4);
    uint32_t count = (uint32_t)isam_decode_uint(buf + 8, 4);
    if (isam_decode_uint(buf, 4) != id ||
        (flags != ISAM_INDEX_UNIQUE && flags != ISAM_INDEX_DUPLICATES) ||
        count == 0 || count > ISAM_MAX_KEY_PARTS ||
        !isam_all_zero(buf + 12, DEF_HEADER - 12))
        return fail(EIO);

    size_t used = DEF_HEADER + count * DEF_PART;
    if (used < ISAM_DEF_SIZE &&
        !isam_all_zero(buf + used, ISAM_DEF_SIZE - used))
        return fail(EIO);

    struct isam_index_def tmp = { .flags = flags, .nparts = count };
    for (size_t i = 0; i < count; i++) {
        const unsigned char *src = buf + DEF_HEADER + i * DEF_PART;
        if (!decode_part(&tmp.parts[i], src, schema->min_len))
            return failure;

        if (tmp.parts[i].part_len > SIZE_MAX - tmp.key_len)
            return fail(EIO);

        tmp.key_len += tmp.parts[i].part_len;
    }

    struct isam_index_def *index = malloc(sizeof *index);
    if (index == NULL)
        return failure;

    *index = tmp;
    schema->indexes[id] = index;
    return success;
}
