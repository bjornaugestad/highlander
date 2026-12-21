#include "isam.h"
#include <errno.h>

status_t isam_env_open(const char *path, struct isam_env **out_env)
{
    (void)path;
    (void)out_env;
    return fail(ENOSYS);
}

status_t isam_env_close(struct isam_env *env)
{
    (void)env;
    return fail(ENOSYS);
}
