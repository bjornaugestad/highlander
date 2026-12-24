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
    pthread_mutex_t mutex;
    struct isam_shared_file *files;
};

struct isam_env *isam_env_new(void)
{
    struct isam_env *p = calloc(1, sizeof *p);
    if (p == NULL)
        return NULL;

    int rc = pthread_mutex_init(&p->mutex, NULL);
    if (rc != 0) {
        free(p);
        errno = rc;
        return NULL;
    }

    p->ops = isam_io_posix_ops();
    return p;
}

void isam_env_free(struct isam_env *p)
{
    assert(p != NULL);
    assert(p->path == NULL);
    assert(p->files == NULL);

    if (pthread_mutex_destroy(&p->mutex) != 0)
        abort();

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
    assert(p->files == NULL);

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
    assert(p->files == NULL);
    assert(ops != NULL);
    assert(ops->open != NULL && ops->close != NULL && ops->unlink != NULL);
    assert(ops->read_at != NULL && ops->write_at != NULL);
    assert(ops->identify != NULL);
    assert(ops->get_size != NULL && ops->sync != NULL);

    p->ops = ops;
}

static bool same(struct isam_io_identity a, struct isam_io_identity b)
{
    return a.device == b.device && a.inode == b.inode;
}

/* Called with the registry locked. No backend calls under this lock. */
static struct isam_shared_file *claim(struct isam_env *p,
    struct isam_io_identity dat, struct isam_io_identity idx)
{
    assert(p != NULL && p->path != NULL);
    assert(!same(dat, idx));

    for (struct isam_shared_file *s = p->files; s; s = s->next) {
        bool data_match = same(s->dat, dat);
        bool index_match = same(s->idx, idx);
        if (data_match && index_match) {
            if (s->references == SIZE_MAX) {
                errno = EOVERFLOW;
                return NULL;
            }

            s->references++;
            return s;
        }

        if (data_match || index_match || same(s->dat, idx) || same(s->idx, dat)) {
            errno = EBUSY;
            return NULL;
        }
    }

    struct isam_shared_file *s = calloc(1, sizeof *s);
    if (s == NULL)
        return NULL;

    int rc = pthread_rwlock_init(&s->latch, NULL);
    if (rc != 0) {
        free(s);
        errno = rc;
        return NULL;
    }

    s->dat = dat;
    s->idx = idx;
    s->references = 1;
    s->next = p->files;
    p->files = s;
    return s;
}

struct isam_shared_file *isam_env_attach(struct isam_env *p,
    int dat_fd, int idx_fd)
{
    assert(p != NULL && p->path != NULL);
    assert(dat_fd >= 0 && idx_fd >= 0);

    const struct isam_io_ops *ops = p->ops;
    struct isam_io_identity dat, idx;
    if (!ops->identify(ops->context, dat_fd, &dat) ||
        !ops->identify(ops->context, idx_fd, &idx))
        return NULL;

    if (same(dat, idx)) {
        errno = EIO;
        return NULL;
    }

    int rc = pthread_mutex_lock(&p->mutex);
    if (rc != 0) {
        errno = rc;
        return NULL;
    }

    struct isam_shared_file *s = claim(p, dat, idx);
    if (pthread_mutex_unlock(&p->mutex) != 0)
        abort();

    return s;
}

void isam_env_detach(struct isam_env *p, struct isam_shared_file *shared)
{
    assert(p != NULL && p->path != NULL);
    assert(shared != NULL);

    if (pthread_mutex_lock(&p->mutex) != 0)
        abort();

    assert(shared->references > 0);

    shared->references--;
    if (shared->references == 0) {
        struct isam_shared_file **link = &p->files;
        while (*link != shared) {
            assert(*link != NULL);

            link = &(*link)->next;
        }

        *link = shared->next;
        if (pthread_rwlock_destroy(&shared->latch) != 0)
            abort();

        free(shared);
    }

    if (pthread_mutex_unlock(&p->mutex) != 0)
        abort();
}
