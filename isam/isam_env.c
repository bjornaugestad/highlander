#include "isam.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

struct isam_env {
    char *path;
};

status_t isam_env_open(const char *path, struct isam_env **out_env)
{
    assert(path != NULL);
    assert(*path != '\0');
    assert(out_env != NULL);

    struct isam_env *env = malloc(sizeof *env);
    if (env == NULL)
        return fail(ENOMEM);

    env->path = strdup(path);
    if (env->path == NULL) {
        free(env);
        return fail(ENOMEM);
    }

    *out_env = env;
    return success;
}

status_t isam_env_close(struct isam_env *env)
{
    assert(env != NULL);
    assert(env->path != NULL);
    assert(*env->path != '\0');
    free(env->path);
    free(env);
    return success;
}
