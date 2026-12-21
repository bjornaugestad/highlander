#include "isam.h"
#include <errno.h>

status_t isam_file_create(
    struct isam_env *env,
    const char *name,
    const struct isam_schema *schema)
{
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
    (void)env;
    (void)name;
    (void)out_file;
    return fail(ENOSYS);
}

status_t isam_file_close(struct isam_file *file)
{
    (void)file;
    return fail(ENOSYS);
}
