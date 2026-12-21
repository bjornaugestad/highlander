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
    struct isam_env *p = malloc(sizeof *p);
    if (p == NULL)
        return NULL;

    p->path = NULL;
    return p;
}

void isam_env_free(struct isam_env *p)
{
    assert(p != NULL);
    assert(p->path == NULL);

    free(p);
}

status_t isam_env_open(struct isam_env *p, const char *path)
{
    assert(p != NULL);
    assert(p->path == NULL);
    assert(path != NULL);
    assert(*path != '\0');

    struct stat st;
    if (stat(path, &st) != 0)
        return failure;

    if (!S_ISDIR(st.st_mode))
        return fail(ENOTDIR);

    p->path = strdup(path);
    if (p->path == NULL)
        return failure;

    return success;
}

status_t isam_env_close(struct isam_env *p)
{
    assert(p != NULL);
    assert(p->path != NULL);
    assert(*p->path != '\0');

    free(p->path);
    p->path = NULL;
    return success;
}
