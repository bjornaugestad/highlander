#include "isam.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>

struct isam_schema {
    size_t min_len;
    size_t max_len;
};

struct isam_schema *isam_schema_new(void)
{
    struct isam_schema *p = malloc(sizeof *p);
    if (p == NULL)
        return NULL;

    p->min_len = 0;
    p->max_len = 0;
    return p;
}

void isam_schema_free(struct isam_schema *p)
{
    assert(p != NULL);

    free(p);
}

status_t isam_schema_set_record_lengths(
    struct isam_schema *p,
    size_t min_len,
    size_t max_len)
{
    assert(p != NULL);
    assert(min_len <= max_len);

    p->min_len = min_len;
    p->max_len = max_len;
    return success;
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
    struct isam_schema *schema,
    uint32_t flags,
    uint32_t *out_index_id,
    struct isam_index_def **out_index)
{
    assert(schema != NULL);
    assert(flags == ISAM_INDEX_UNIQUE || flags == ISAM_INDEX_DUPLICATES);
    assert(out_index_id != NULL);
    assert(out_index != NULL);

    (void)schema;
    (void)flags;
    (void)out_index_id;
    (void)out_index;
    return fail(ENOSYS);
}

status_t isam_index_def_add_part(
    struct isam_index_def *index,
    uint64_t record_offset,
    size_t len,
    uint32_t type)
{
    assert(index != NULL);
    assert(len > 0);
    assert(type == ISAM_KEY_BYTES || type == ISAM_KEY_UINT ||
        type == ISAM_KEY_SINT);

    (void)index;
    (void)record_offset;
    (void)len;
    (void)type;
    return fail(ENOSYS);
}
