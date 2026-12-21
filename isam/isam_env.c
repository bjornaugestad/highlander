#include "isam.h"
#include "isam_env_internal.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

struct isam_env {
    char *path;
    const struct isam_io_ops *ops;
    size_t nfiles;
};

struct isam_env *isam_env_new(void)
{
    struct isam_env *p = calloc(1, sizeof *p);
    if (p == NULL)
        return NULL;

    p->ops = isam_io_posix_ops();
    return p;
}

void isam_env_free(struct isam_env *p)
{
    assert(p != NULL);
    assert(p->path == NULL);
    assert(p->nfiles == 0);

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
    assert(p->nfiles == 0);

    free(p->path);
    p->path = NULL;
    return success;
}

const char *isam_env_get_path(const struct isam_env *p)
{
    assert(p != NULL);
    assert(p->path != NULL);

    return p->path;
}

const struct isam_io_ops *isam_env_get_io_ops(const struct isam_env *p)
{
    assert(p != NULL);
    assert(p->ops != NULL);

    return p->ops;
}

void isam_env_set_io_ops(struct isam_env *p, const struct isam_io_ops *ops)
{
    assert(p != NULL);
    assert(p->path == NULL);
    assert(p->nfiles == 0);
    assert(ops != NULL);
    assert(ops->open != NULL && ops->close != NULL && ops->unlink != NULL);
    assert(ops->read_at != NULL && ops->write_at != NULL);
    assert(ops->get_size != NULL && ops->sync != NULL);

    p->ops = ops;
}

void isam_env_file_opened(struct isam_env *p)
{
    assert(p != NULL);
    assert(p->path != NULL);
    assert(p->nfiles < SIZE_MAX);

    p->nfiles++;
}

void isam_env_file_closed(struct isam_env *p)
{
    assert(p != NULL);
    assert(p->path != NULL);
    assert(p->nfiles > 0);

    p->nfiles--;
}
