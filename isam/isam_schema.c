#include "isam.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>

struct isam_index_def {
    uint32_t flags;
};

struct isam_schema {
    size_t min_len;
    size_t max_len;
    struct isam_index_def *indexes[ISAM_MAX_INDEXES];
};

static struct isam_index_def *isam_index_def_new(uint32_t flags)
{
    assert(flags == ISAM_INDEX_UNIQUE || flags == ISAM_INDEX_DUPLICATES);

    struct isam_index_def *p = malloc(sizeof *p);
    if (p == NULL)
        return NULL;

    p->flags = flags;
    return p;
}

struct isam_schema *isam_schema_new(size_t min_len, size_t max_len)
{
    assert(min_len <= max_len);

    struct isam_schema *p = malloc(sizeof *p);
    if (p == NULL)
        return NULL;

    p->min_len = min_len;
    p->max_len = max_len;
    for (uint32_t i = 0; i < ISAM_MAX_INDEXES; i++)
        p->indexes[i] = NULL;

    return p;
}

void isam_schema_free(struct isam_schema *p)
{
    assert(p != NULL);

    for (uint32_t i = 0; i < ISAM_MAX_INDEXES; i++)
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

status_t isam_schema_add_index(
    struct isam_schema *p,
    uint32_t flags,
    uint32_t *out_index_id,
    struct isam_index_def **out_index)
{
    assert(p != NULL);
    assert(flags == ISAM_INDEX_UNIQUE || flags == ISAM_INDEX_DUPLICATES);
    assert(out_index_id != NULL);
    assert(out_index != NULL);

    for (uint32_t i = 0; i < ISAM_MAX_INDEXES; i++) {
        if (p->indexes[i] != NULL)
            continue;

        struct isam_index_def *index = isam_index_def_new(flags);
        if (index == NULL)
            return failure;

        p->indexes[i] = index;
        *out_index_id = i;
        *out_index = index;
        return success;
    }

    return fail(ENOSPC);
}

status_t isam_index_def_add_part(
    struct isam_index_def *p,
    uint64_t record_offset,
    size_t len,
    uint32_t type)
{
    assert(p != NULL);
    assert(len > 0);
    assert(type == ISAM_KEY_BYTES || type == ISAM_KEY_UINT ||
        type == ISAM_KEY_SINT);

    (void)p;
    (void)record_offset;
    (void)len;
    (void)type;
    return fail(ENOSYS);
}

struct isam_index_def *isam_schema_get_index(
    struct isam_schema *p,
    uint32_t index_id)
{
    assert(p != NULL);
    assert(index_id < ISAM_MAX_INDEXES);

    return p->indexes[index_id];
}

uint32_t isam_index_def_get_flags(const struct isam_index_def *p)
{
    assert(p != NULL);

    return p->flags;
}
