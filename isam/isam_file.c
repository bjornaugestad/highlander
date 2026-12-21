#include "isam.h"
#include <assert.h>
#include <errno.h>

status_t isam_file_create(
    struct isam_env *p,
    const char *name,
    const struct isam_schema *schema)
{
    assert(p != NULL);
    assert(name != NULL);
    assert(*name != '\0');
    assert(schema != NULL);

    (void)p;
    (void)name;
    (void)schema;
    return fail(ENOSYS);
}

status_t isam_file_open(
    struct isam_env *p,
    const char *name,
    struct isam_file **out_file)
{
    assert(p != NULL);
    assert(name != NULL);
    assert(*name != '\0');
    assert(out_file != NULL);

    (void)p;
    (void)name;
    (void)out_file;
    return fail(ENOSYS);
}

status_t isam_file_close(struct isam_file *p)
{
    assert(p != NULL);

    (void)p;
    return fail(ENOSYS);
}
