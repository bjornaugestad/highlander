#include "isam_handle_internal.h"
#include "isam.h"
#include "isam_env_internal.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <limits.h>
#include <unistd.h>

struct error_slot {
    struct isam_error error;
    struct error_slot *next;
};

struct isam_env {
    char *path;
    int directory_fd;
    bool readonly;
    const struct isam_io_ops *ops;
    pthread_mutex_t mutex;
    pthread_key_t error_key;
    struct error_slot *errors;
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

    rc = pthread_key_create(&p->error_key, NULL);
    if (rc != 0) {
        if (pthread_mutex_destroy(&p->mutex) != 0)
            abort();

        free(p);
        errno = rc;
        return NULL;
    }

    p->ops = isam_io_posix_ops();
    return p;
}

void isam_env_free(struct isam_env *p)
{
    if (p == NULL)
        return;

    assert(p->path == NULL);
    assert(p->files == NULL);

    if (pthread_key_delete(p->error_key) != 0)
        abort();

    while (p->errors != NULL) {
        struct error_slot *slot = p->errors;
        p->errors = slot->next;
        free(slot);
    }

    if (pthread_mutex_destroy(&p->mutex) != 0)
        abort();

    free(p);
}

const struct isam_error *isam_last_error(const struct isam_env *p)
{
    assert(p != NULL);

    const struct error_slot *slot = pthread_getspecific(p->error_key);
    if (slot == NULL || slot->error.operation == ISAM_IO_NONE)
        return NULL;

    return &slot->error;
}

void isam_env_clear_error(const struct isam_env *p)
{
    assert(p != NULL);

    struct error_slot *slot = pthread_getspecific(p->error_key);
    if (slot != NULL)
        slot->error.operation = ISAM_IO_NONE;
}

/* Called only after releasing the pair latch and registry mutex.
 * The thread owns the contents. The environment owns the allocation,
 * even if the thread exits before the environment is destroyed. */
static struct error_slot *new_slot(struct isam_env *p)
{
    assert(p != NULL);

    struct error_slot *slot = malloc(sizeof *slot);
    if (slot == NULL)
        return NULL;

    if (pthread_setspecific(p->error_key, slot) != 0) {
        free(slot);
        return NULL;
    }

    if (pthread_mutex_lock(&p->mutex) != 0)
        abort();

    slot->next = p->errors;
    p->errors = slot;
    if (pthread_mutex_unlock(&p->mutex) != 0)
        abort();

    return slot;
}

status_t isam_env_result(struct isam_env *p, status_t result)
{
    assert(p != NULL);
    assert(result == success || result == failure);

    int cause = errno;
    const struct isam_error *error = result ? NULL : isam_io_pending();
    if (error == NULL) {
        isam_env_clear_error(p);
    } else {
        struct error_slot *slot = pthread_getspecific(p->error_key);
        if (slot == NULL)
            slot = new_slot(p);

        if (slot != NULL) {
            slot->error = *error;
            slot->error.cause = cause;
        }
    }

    errno = cause;
    return result;
}

static status_t open_env(struct isam_env *p, const char *path, bool readonly)
{
    assert(p != NULL && p->path == NULL);
    assert(path != NULL && *path != '\0');

    isam_error_begin(-1);
    char resolved[PATH_MAX];
    if (realpath(path, resolved) == NULL)
        return isam_io_failure(ISAM_IO_OPEN, ISAM_COMPONENT_DIR);

    int fd = open(resolved, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd == -1)
        return isam_io_failure(ISAM_IO_OPEN, ISAM_COMPONENT_DIR);

    if (!isam_lock_fd(fd, readonly)) {
        int cause = errno;
        (void)close(fd);
        errno = cause;
        return isam_io_failure(ISAM_IO_LOCK, ISAM_COMPONENT_DIR);
    }

    p->path = strdup(resolved);

    if (p->path == NULL) {
        int cause = errno;
        (void)close(fd);
        return fail(cause);
    }

    p->directory_fd = fd;
    p->readonly = readonly;
    return success;
}

status_t isam_env_bind(struct isam_env *p, const char *path)
{
    assert(p != NULL && p->path == NULL);
    assert(path != NULL && *path != '\0');

    return isam_env_result(p, open_env(p, path, false));
}

status_t isam_env_bind_readonly(struct isam_env *p, const char *path)
{
    assert(p != NULL && p->path == NULL);
    assert(path != NULL && *path != '\0');

    return isam_env_result(p, open_env(p, path, true));
}

bool isam_env_is_readonly(const struct isam_env *p)
{
    assert(p != NULL && p->path != NULL);

    return p->readonly;
}

status_t isam_env_unbind(struct isam_env *p)
{
    assert(p != NULL);
    assert(p->path != NULL);
    assert(*p->path != '\0');
    assert(p->files == NULL);

    isam_error_begin(-1);
    free(p->path);
    p->path = NULL;
    if (close(p->directory_fd) == -1)
        return isam_env_result(p,
            isam_io_failure(ISAM_IO_CLOSE, ISAM_COMPONENT_DIR));

    return isam_env_result(p, success);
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
    assert(ops->pin != NULL && ops->unpin != NULL);
    assert(ops->get_size != NULL && ops->sync != NULL);

    p->ops = ops;
}

static bool same(struct isam_io_identity a, struct isam_io_identity b)
{
    return a.device == b.device && a.inode == b.inode;
}

/* Called with the registry locked. Only nonblocking ownership hooks. */
static struct isam_shared_file *claim(struct isam_env *p,
    struct isam_io_identity dat, struct isam_io_identity idx,
    int dat_fd, int idx_fd)
{
    assert(p != NULL && p->path != NULL);
    assert(!same(dat, idx));
    assert(dat_fd >= 0 && idx_fd >= 0);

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

    const struct isam_io_ops *ops = p->ops;
    s->dat_guard = ops->pin(ops->context, dat_fd, p->readonly);
    if (s->dat_guard >= 0)
        s->idx_guard = ops->pin(ops->context, idx_fd, p->readonly);

    if (s->dat_guard < 0 || s->idx_guard < 0) {
        int cause = errno;
        isam_io_failure(ISAM_IO_LOCK, s->dat_guard < 0
            ? ISAM_COMPONENT_DAT : ISAM_COMPONENT_IDX);
        if (s->dat_guard >= 0)
            (void)ops->unpin(ops->context, s->dat_guard);

        if (pthread_rwlock_destroy(&s->latch) != 0)
            abort();

        free(s);
        errno = cause;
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
    if (!ops->identify(ops->context, dat_fd, &dat)) {
        isam_io_failure(ISAM_IO_IDENTIFY, ISAM_COMPONENT_DAT);
        return NULL;
    }

    if (!ops->identify(ops->context, idx_fd, &idx)) {
        isam_io_failure(ISAM_IO_IDENTIFY, ISAM_COMPONENT_IDX);
        return NULL;
    }

    if (same(dat, idx)) {
        errno = EIO;
        return NULL;
    }

    int rc = pthread_mutex_lock(&p->mutex);
    if (rc != 0) {
        errno = rc;
        return NULL;
    }

    struct isam_shared_file *s = claim(p, dat, idx, dat_fd, idx_fd);
    if (pthread_mutex_unlock(&p->mutex) != 0)
        abort();

    return s;
}

status_t isam_env_detach(struct isam_env *p, struct isam_shared_file *shared,
    enum isam_component *failed)
{
    assert(p != NULL && p->path != NULL);
    assert(shared != NULL);

    if (pthread_mutex_lock(&p->mutex) != 0)
        abort();

    assert(shared->references > 0);

    int cause = 0;
    enum isam_component component = ISAM_COMPONENT_IDX;
    shared->references--;
    if (shared->references == 0) {
        struct isam_shared_file **link = &p->files;
        while (*link != shared) {
            assert(*link != NULL);

            link = &(*link)->next;
        }

        *link = shared->next;
        const struct isam_io_ops *ops = p->ops;
        if (!ops->unpin(ops->context, shared->idx_guard))
            cause = errno;

        if (!ops->unpin(ops->context, shared->dat_guard) && cause == 0) {
            cause = errno;
            component = ISAM_COMPONENT_DAT;
        }

        if (pthread_rwlock_destroy(&shared->latch) != 0)
            abort();

        free(shared);
    }

    if (pthread_mutex_unlock(&p->mutex) != 0)
        abort();

    if (cause != 0 && failed != NULL)
        *failed = component;

    return cause ? fail(cause) : success;
}

static struct isam_env *new_environment(const char *path, bool readonly)
{
    assert(path != NULL && *path != '\0');

    struct isam_env *p = isam_env_new();
    if (p == NULL)
        return NULL;

    if (!open_env(p, path, readonly)) {
        int cause = errno;
        isam_env_free(p);
        errno = cause;
        return NULL;
    }

    return p;
}

struct isam_env *isam_env_open(const char *path)
{
    assert(path != NULL && *path != '\0');

    return new_environment(path, false);
}

struct isam_env *isam_env_open_readonly(const char *path)
{
    assert(path != NULL && *path != '\0');

    return new_environment(path, true);
}

status_t isam_env_close(struct isam_env *p)
{
    assert(p != NULL && p->path != NULL && p->files == NULL);

    status_t result = isam_env_unbind(p);
    int cause = errno;
    isam_env_free(p);
    errno = cause;
    return result;
}
