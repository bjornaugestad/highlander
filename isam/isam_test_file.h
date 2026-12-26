#ifndef ISAM_TEST_FILE_H
#define ISAM_TEST_FILE_H

#include "isam.h"

/* Fixtures that inspect raw bytes or exercise a separate open. */
static inline status_t build_and_close(struct isam_env *env, const char *name,
    const struct isam_schema *schema)
{
    assert(env != NULL && name != NULL && *name != '\0');
    assert(schema != NULL);

    struct isam_file *file = isam_file_build(env, name, schema);
    if (file == NULL)
        return failure;

    return isam_file_close(file);
}

#endif
