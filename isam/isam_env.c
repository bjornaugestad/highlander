#include "isam.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

struct isam_env {
    char *path;
};

struct isam_env *isam_env_new(void)
{
    struct isam_env *env = malloc(sizeof *env);
    if (env == NULL) {
        errno = ENOMEM;
        return NULL;
    }
    env->path = NULL;
    return env;
}

void isam_env_free(struct isam_env *env)
{
    assert(env != NULL);
    assert(env->path == NULL);
    free(env);
}

status_t isam_env_open(struct isam_env *env, const char *path)
{
    assert(env != NULL);
    assert(env->path == NULL);
    assert(path != NULL);
    assert(*path != '\0');
    struct stat st;
    if (stat(path, &st) != 0)
        return fail(errno);
    if (!S_ISDIR(st.st_mode))
        return fail(ENOTDIR);

    env->path = strdup(path);
    if (env->path == NULL)
        return fail(ENOMEM);
    return success;
}

status_t isam_env_close(struct isam_env *env)
{
    assert(env != NULL);
    assert(env->path != NULL);
    assert(*env->path != '\0');
    free(env->path);
    env->path = NULL;
    return success;
}
