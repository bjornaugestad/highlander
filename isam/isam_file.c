#include "isam.h"
#include <assert.h>
#include <errno.h>

status_t isam_file_create(
    struct isam_env *env,
    const char *name,
    const struct isam_schema *schema)
{
    assert(env != NULL);
    assert(name != NULL);
    assert(*name != '\0');
    assert(schema != NULL);

    (void)env;
    (void)name;
    (void)schema;
    return fail(ENOSYS);
}

status_t isam_file_open(
    struct isam_env *env,
    const char *name,
    struct isam_file **out_file)
{
    assert(env != NULL);
    assert(name != NULL);
    assert(*name != '\0');
    assert(out_file != NULL);

    (void)env;
    (void)name;
    (void)out_file;
    return fail(ENOSYS);
}

status_t isam_file_close(struct isam_file *file)
{
    assert(file != NULL);

    (void)file;
    return fail(ENOSYS);
}
