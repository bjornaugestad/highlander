#include "isam.h"
#include "isam_key.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

struct isam_index_def {
    uint32_t flags;
    size_t nparts;
    size_t key_len;
    struct isam_key_part parts[ISAM_MAX_KEY_PARTS];
};

struct isam_schema {
    size_t min_len;
    size_t max_len;
    struct isam_index_def *indexes[ISAM_MAX_INDEXES + 1];
};

static struct isam_index_def *isam_index_def_new(uint32_t flags)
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
    assert(p != NULL);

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

status_t isam_schema_add_primary(struct isam_schema *p, uint32_t flags)
{
    assert(p != NULL);
    assert(flags == ISAM_INDEX_UNIQUE || flags == ISAM_INDEX_DUPLICATES);

    if (p->indexes[ISAM_INDEX_PRIMARY] != NULL)
        return fail(EEXIST);

    struct isam_index_def *index = isam_index_def_new(flags);
    if (index == NULL)
        return failure;

    p->indexes[ISAM_INDEX_PRIMARY] = index;
    return success;
}

status_t isam_schema_add_index(
    struct isam_schema *p,
    uint32_t flags,
    uint32_t *out_index_id)
{
    assert(p != NULL);
    assert(flags == ISAM_INDEX_UNIQUE || flags == ISAM_INDEX_DUPLICATES);
    assert(out_index_id != NULL);

    for (uint32_t i = ISAM_INDEX_PRIMARY + 1;
        i <= ISAM_MAX_INDEXES; i++) {
        if (p->indexes[i] != NULL)
            continue;

        struct isam_index_def *index = isam_index_def_new(flags);
        if (index == NULL)
            return failure;

        p->indexes[i] = index;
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
    uint32_t key_type)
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

uint32_t isam_index_def_get_flags(const struct isam_index_def *p)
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
