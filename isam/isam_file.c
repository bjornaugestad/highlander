#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "isam_handle_internal.h"
#include "isam.h"
#include "isam_dat.h"
#include "isam_idx.h"
#include "isam_key.h"
#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>

struct isam_file *isam_file_new(void)
{
    struct isam_file *p = calloc(1, sizeof *p);
    if (p == NULL)
        return NULL;

    p->dat_fd = -1;
    p->idx_fd = -1;
    return p;
}

void isam_file_free(struct isam_file *p)
{
    if (p == NULL)
        return;

    assert(p->dat_fd == -1);
    assert(p->idx_fd == -1);
    assert(p->env == NULL && p->shared == NULL);
    assert(p->schema == NULL && !p->indexed);

    free(p);
}

static char *file_path_new(const char *directory, const char *name,
    const char *suffix)
{
    assert(directory != NULL);
    assert(suffix != NULL);
    assert(*directory != '\0');
    assert(name != NULL);
    assert(*name != '\0');

    char *p;
    if (asprintf(&p, "%s/%s%s", directory, name, suffix) < 0)
        return NULL;

    return p;
}

/* The caller holds the shared read latch for both components. */
static status_t read_pair(struct isam_file *p, const struct isam_io_ops *ops,
    int dat_fd, int idx_fd)
{
    assert(p != NULL && p->schema == NULL && !p->indexed);
    assert(ops != NULL && dat_fd >= 0 && idx_fd >= 0);

    struct isam_schema *schema;
    uint64_t nslots, npages;
    if (!isam_dat_read_metadata(ops, dat_fd, &schema, &nslots))
        return failure;

    isam_error_begin(idx_fd);
    struct isam_idx_header header;
    if (!isam_idx_read_metadata(ops, idx_fd, &header, &npages)) {
        int cause = errno;
        isam_schema_free(schema);
        return fail(cause);
    }

    size_t record_len = isam_schema_get_min_len(schema);
    if (header.record_len != record_len) {
        isam_schema_free(schema);
        return fail(EIO);
    }

    bool indexed = false;
    for (uint32_t id = ISAM_INDEX_PRIMARY; id <= ISAM_MAX_INDEXES; id++) {
        if (isam_schema_get_index(schema, id) != NULL)
            indexed = true;
        else if (header.roots[id - 1]) {
            isam_schema_free(schema);
            return fail(EIO);
        }
    }

    p->schema = schema;
    p->indexed = indexed;
    p->record_len = record_len;
    return success;
}

static status_t lock_pair(struct isam_shared_file *p, bool write)
{
    assert(p != NULL);

    int rc = write ? pthread_rwlock_wrlock(&p->latch) :
        pthread_rwlock_rdlock(&p->latch);
    if (rc != 0)
        return fail(rc);

    if (!p->failed)
        return success;

    if (pthread_rwlock_unlock(&p->latch) != 0)
        abort();

    return fail(EIO);
}

static status_t attach_pair(struct isam_file *p, struct isam_env *env,
    int dat_fd, int idx_fd)
{
    assert(p != NULL && env != NULL);
    assert(p->env == NULL && p->shared == NULL && p->schema == NULL);
    assert(p->dat_fd == -1 && p->idx_fd == -1);
    assert(dat_fd >= 0 && idx_fd >= 0 && dat_fd != idx_fd);

    struct isam_shared_file *shared = isam_env_attach(env, dat_fd, idx_fd);
    if (shared == NULL)
        return failure;

    int cause;
    if (!lock_pair(shared, false)) {
        cause = errno;
        goto detach;
    }

    const struct isam_io_ops *ops = isam_env_get_io_ops(env);
    status_t result = read_pair(p, ops, dat_fd, idx_fd);
    cause = errno;
    if (pthread_rwlock_unlock(&shared->latch) != 0)
        abort();

    if (!result)
        goto detach;

    p->env = env;
    p->shared = shared;
    p->dat_fd = dat_fd;
    p->idx_fd = idx_fd;
    return success;

detach:
    isam_env_detach(env, shared, NULL);
    return fail(cause);
}

static status_t build_file(
    struct isam_file *file,
    struct isam_env *p,
    const char *name,
    const struct isam_schema *schema)
{
    assert(file != NULL && p != NULL);
    assert(name != NULL);
    assert(*name != '\0');
    assert(schema != NULL);

    isam_error_begin(-1);
    if (isam_env_is_readonly(p))
        return fail(EROFS);

    const char *directory = isam_env_get_path(p);
    size_t record_len = isam_schema_get_min_len(schema);
    if (record_len == 0 || record_len != isam_schema_get_max_len(schema))
        return fail(ENOTSUP);

    for (uint32_t id = ISAM_INDEX_PRIMARY; id <= ISAM_MAX_INDEXES; id++) {
        const struct isam_index_def *def = isam_schema_get_index(schema, id);
        if (id == ISAM_INDEX_PRIMARY && def != NULL &&
            isam_index_def_get_flags(def) != ISAM_INDEX_UNIQUE)
            return fail(EINVAL);

        if (def != NULL && isam_index_def_get_nparts(def) == 0)
            return fail(EINVAL);
    }

    unsigned char header[ISAM_DAT_HEADER_LEN];
    if (!isam_dat_header_encode(header, sizeof header, record_len))
        return failure;

    char *path = file_path_new(directory, name, ".dat");
    if (path == NULL)
        return failure;

    const struct isam_io_ops *ops = isam_env_get_io_ops(p);
    int fd;
    if (!isam_io_open(ops, path, ISAM_IO_CREATE_NEW, &fd)) {
        isam_io_failure(ISAM_IO_CREATE, ISAM_COMPONENT_DAT);
        int cause = errno;
        free(path);
        return fail(cause);
    }

    status_t result = isam_io_write_exact(ops, fd, 0, header, sizeof header);
    if (result)
        result = isam_dat_write_definitions(ops, fd, schema);

    if (result) {
        /* The gap in this new file reads as zero. */
        const unsigned char zero = 0;
        result = isam_io_write_exact(ops, fd, ISAM_DAT_PREFIX_LEN - 1,
            &zero, 1);
    }

    char *idx = NULL;
    int idx_fd;
    int cause;
    if (!result)
        goto remove_data;

    idx = file_path_new(directory, name, ".idx");
    if (idx == NULL || !isam_idx_build(ops, idx, record_len, &idx_fd))
        goto remove_data;

    if (!attach_pair(file, p, fd, idx_fd)) {
        cause = errno;
        (void)isam_io_close(ops, idx_fd);
        (void)isam_io_unlink(ops, idx);
        errno = cause;
        goto remove_data;
    }

    free(idx);
    free(path);
    return success;

remove_data:
    cause = errno;
    (void)isam_io_close(ops, fd);
    (void)isam_io_unlink(ops, path);
    free(idx);
    free(path);
    return fail(cause);
}

static status_t open_file(
    struct isam_file *p,
    struct isam_env *env,
    const char *name)
{
    assert(p != NULL);
    assert(p->dat_fd == -1);
    assert(p->idx_fd == -1);
    assert(p->env == NULL && p->shared == NULL);
    assert(p->schema == NULL && !p->indexed);
    assert(env != NULL);
    assert(name != NULL);
    assert(*name != '\0');

    isam_error_begin(-1);
    const char *directory = isam_env_get_path(env);
    const struct isam_io_ops *ops = isam_env_get_io_ops(env);
    char *path = file_path_new(directory, name, ".dat");
    if (path == NULL)
        return failure;

    int dat_fd;
    enum isam_io_open_mode mode = isam_env_is_readonly(env)
        ? ISAM_IO_OPEN_READONLY : ISAM_IO_OPEN_EXISTING;
    status_t result = isam_io_open(ops, path, mode, &dat_fd);
    int cause = errno;
    free(path);
    if (!result) {
        errno = cause;
        return isam_io_failure(ISAM_IO_OPEN, ISAM_COMPONENT_DAT);
    }

    path = file_path_new(directory, name, ".idx");
    if (path == NULL) {
        cause = errno;
        goto close_data;
    }

    int idx_fd;
    result = isam_io_open(ops, path, mode, &idx_fd);
    cause = errno;
    free(path);
    if (!result) {
        isam_io_failure(ISAM_IO_OPEN, ISAM_COMPONENT_IDX);
        goto close_data;
    }

    if (attach_pair(p, env, dat_fd, idx_fd))
        return success;

    cause = errno;
    (void)isam_io_close(ops, idx_fd);
close_data:
    (void)isam_io_close(ops, dat_fd);
    return fail(cause);
}

static status_t close_file(struct isam_file *p)
{
    assert(p != NULL);
    assert(p->dat_fd >= 0);
    assert(p->idx_fd >= 0);
    assert(p->env != NULL);
    assert(p->shared != NULL);
    assert(p->schema != NULL);

    isam_error_begin(-1);
    if (p->open_cursors != 0)
        return fail(EBUSY);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    status_t result = isam_io_close(ops, p->idx_fd);
    int cause = errno;
    status_t data_result = isam_io_close(ops, p->dat_fd);
    int data_cause = errno;
    isam_schema_free(p->schema);
    p->schema = NULL;
    p->indexed = false;
    enum isam_component failed;
    status_t released = isam_env_detach(p->env, p->shared, &failed);
    p->shared = NULL;
    p->env = NULL;
    p->dat_fd = -1;
    p->idx_fd = -1;
    p->record_len = 0;
    if (!result) {
        errno = cause;
        return isam_io_failure(ISAM_IO_CLOSE, ISAM_COMPONENT_IDX);
    }

    if (!data_result) {
        errno = data_cause;
        return isam_io_failure(ISAM_IO_CLOSE, ISAM_COMPONENT_DAT);
    }

    if (!released)
        return isam_io_failure(ISAM_IO_CLOSE, failed);

    return success;
}

struct isam_file *isam_file_build(struct isam_env *p, const char *name,
    const struct isam_schema *schema)
{
    assert(p != NULL);
    assert(name != NULL && *name != '\0');
    assert(schema != NULL);

    isam_env_clear_error(p);
    struct isam_file *file = isam_file_new();
    if (file == NULL)
        return NULL;

    if (!isam_env_result(p, build_file(file, p, name, schema))) {
        int cause = errno;
        isam_file_free(file);
        errno = cause;
        return NULL;
    }

    return file;
}

struct isam_file *isam_file_build_from_spec(struct isam_env *p,
    const struct isam_table_spec *table)
{
    assert(p != NULL);
    assert(table != NULL);
    assert(table->name != NULL && *table->name != '\0');
    assert(table->min_len <= table->max_len);

    isam_env_clear_error(p);
    struct isam_schema *schema = isam_schema_new(table->min_len, table->max_len);
    if (schema == NULL)
        return NULL;

    struct isam_file *file = NULL;
    if (isam_schema_add_specs(schema, table->indexes))
        file = isam_file_build(p, table->name, schema);

    int cause = errno;
    isam_schema_free(schema);
    errno = cause;
    return file;
}

status_t isam_file_bind(struct isam_file *p, struct isam_env *env,
    const char *name)
{
    assert(p != NULL && env != NULL);
    assert(name != NULL && *name != '\0');

    return isam_env_result(env, open_file(p, env, name));
}

status_t isam_file_unbind(struct isam_file *p)
{
    assert(p != NULL && p->env != NULL);

    struct isam_env *env = p->env;
    return isam_env_result(env, close_file(p));
}

const struct isam_schema *isam_file_get_schema(const struct isam_file *p)
{
    assert(p != NULL);
    assert(p->env != NULL);
    assert(p->shared != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(p->schema != NULL);

    return p->schema;
}

status_t isam_file_read_lock(const struct isam_file *p)
{
    assert(p != NULL && p->shared != NULL);

    isam_error_begin(p->idx_fd);
    isam_env_clear_error(p->env);
    return lock_pair(p->shared, false);
}

status_t isam_file_write_lock(const struct isam_file *p)
{
    assert(p != NULL && p->shared != NULL);

    isam_error_begin(p->idx_fd);
    isam_env_clear_error(p->env);
    if (isam_env_is_readonly(p->env))
        return fail(EROFS);

    return lock_pair(p->shared, true);
}

status_t isam_file_unlock(const struct isam_file *p, status_t result)
{
    assert(p != NULL && p->shared != NULL);

    int cause = errno;
    if (pthread_rwlock_unlock(&p->shared->latch) != 0)
        abort();

    errno = cause;
    return result ? success : isam_env_result(p->env, result);
}

status_t isam_file_write_unlock(const struct isam_file *p, status_t result)
{
    assert(p != NULL && p->shared != NULL);

    if (!result && isam_io_write_attempted())
        p->shared->failed = true;

    return isam_file_unlock(p, result);
}

struct isam_file *isam_file_open(struct isam_env *env, const char *name)
{
    assert(env != NULL && name != NULL && *name != '\0');

    isam_env_clear_error(env);
    struct isam_file *p = isam_file_new();
    if (p == NULL)
        return NULL;

    if (!isam_file_bind(p, env, name)) {
        int cause = errno;
        isam_file_free(p);
        errno = cause;
        return NULL;
    }

    return p;
}

status_t isam_file_close(struct isam_file *p)
{
    assert(p != NULL && p->env != NULL);

    status_t result = isam_file_unbind(p);
    if (p->open_cursors != 0)
        return result;

    int cause = errno;
    isam_file_free(p);
    errno = cause;
    return result;
}
