#include "isam.h"
#include <assert.h>
#include <errno.h>

status_t isam_schema_create(struct isam_schema **out_schema)
{
    assert(out_schema != NULL);

    (void)out_schema;
    return fail(ENOSYS);
}

status_t isam_schema_destroy(struct isam_schema *schema)
{
    assert(schema != NULL);

    (void)schema;
    return fail(ENOSYS);
}

status_t isam_schema_set_record_lengths(
    struct isam_schema *schema,
    size_t min_len,
    size_t max_len)
{
    assert(schema != NULL);
    assert(min_len <= max_len);

    (void)schema;
    (void)min_len;
    (void)max_len;
    return fail(ENOSYS);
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
