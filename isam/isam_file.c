#include "isam.h"
#include "isam_dat.h"
#include "isam_env_internal.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

struct isam_file {
    struct isam_env *env;
    int fd;
    size_t record_len;
};

struct isam_file *isam_file_new(void)
{
    struct isam_file *p = calloc(1, sizeof *p);
    if (p == NULL)
        return NULL;

    p->fd = -1;
    return p;
}

void isam_file_free(struct isam_file *p)
{
    assert(p != NULL);
    assert(p->fd == -1);
    assert(p->env == NULL);

    free(p);
}

static char *file_path_new(const char *directory, const char *name)
{
    assert(directory != NULL);
    assert(*directory != '\0');
    assert(name != NULL);
    assert(*name != '\0');

    if (strchr(name, '/') != NULL || strcmp(name, ".") == 0 ||
        strcmp(name, "..") == 0) {
        errno = EINVAL;
        return NULL;
    }

    size_t dirlen = strlen(directory);
    size_t namelen = strlen(name);
    size_t len;
    if (__builtin_add_overflow(dirlen, namelen, &len) ||
        __builtin_add_overflow(len, 2, &len)) {
        errno = EOVERFLOW;
        return NULL;
    }

    char *p = malloc(len);
    if (p == NULL)
        return NULL;

    memcpy(p, directory, dirlen);
    if (p[dirlen - 1] != '/')
        p[dirlen++] = '/';

    memcpy(p + dirlen, name, namelen + 1);
    return p;
}

status_t isam_file_create(
    struct isam_env *p,
    const char *name,
    const struct isam_schema *schema)
{
    assert(p != NULL);
    assert(name != NULL);
    assert(*name != '\0');
    assert(schema != NULL);

    const char *directory = isam_env_get_path(p);
    size_t record_len = isam_schema_get_min_len(schema);
    if (record_len == 0 || record_len != isam_schema_get_max_len(schema))
        return fail(ENOTSUP);

    for (uint32_t index_id = 0; index_id < ISAM_MAX_INDEXES; index_id++) {
        if (isam_schema_get_index(schema, index_id) != NULL)
            return fail(ENOTSUP);
    }

    unsigned char header[ISAM_DAT_HEADER_LEN];
    if (!isam_dat_header_encode(header, sizeof header, record_len))
        return failure;

    char *path = file_path_new(directory, name);
    if (path == NULL)
        return failure;

    const struct isam_io_ops *ops = isam_env_get_io_ops(p);
    int fd;
    if (!isam_io_open(ops, path, ISAM_IO_CREATE_NEW, &fd)) {
        int cause = errno;
        free(path);
        return fail(cause);
    }

    status_t result = isam_io_write_exact(ops, fd, 0, header, sizeof header);
    int cause = errno;
    if (!isam_io_close(ops, fd) && result == success) {
        result = failure;
        cause = errno;
    }

    if (result == failure) {
        (void)isam_io_unlink(ops, path);
        free(path);
        return fail(cause);
    }

    free(path);
    return success;
}

static status_t read_metadata(
    const struct isam_io_ops *ops,
    int fd,
    size_t *out_record_len)
{
    assert(ops != NULL);
    assert(fd >= 0);
    assert(out_record_len != NULL);

    unsigned char header[ISAM_DAT_HEADER_LEN];
    if (!isam_io_read_exact(ops, fd, 0, header, sizeof header))
        return failure;

    size_t record_len;
    if (!isam_dat_header_decode(header, sizeof header, &record_len))
        return failure;

    off_t size;
    if (!isam_io_get_size(ops, fd, &size))
        return failure;

    off_t slot_len;
    if (__builtin_add_overflow(record_len, 1, &slot_len))
        return fail(EOVERFLOW);

    if (size < ISAM_DAT_HEADER_LEN ||
        (size - ISAM_DAT_HEADER_LEN) % slot_len != 0)
        return fail(EIO);

    *out_record_len = record_len;
    return success;
}

status_t isam_file_open(
    struct isam_file *p,
    struct isam_env *env,
    const char *name)
{
    assert(p != NULL);
    assert(p->fd == -1);
    assert(p->env == NULL);
    assert(env != NULL);
    assert(name != NULL);
    assert(*name != '\0');

    const char *directory = isam_env_get_path(env);
    char *path = file_path_new(directory, name);
    if (path == NULL)
        return failure;

    const struct isam_io_ops *ops = isam_env_get_io_ops(env);
    int fd;
    if (!isam_io_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd)) {
        int cause = errno;
        free(path);
        return fail(cause);
    }

    free(path);
    size_t record_len;
    if (!read_metadata(ops, fd, &record_len)) {
        int cause = errno;
        (void)isam_io_close(ops, fd);
        return fail(cause);
    }

    p->env = env;
    p->fd = fd;
    p->record_len = record_len;
    isam_env_file_opened(env);
    return success;
}

status_t isam_file_close(struct isam_file *p)
{
    assert(p != NULL);
    assert(p->fd >= 0);
    assert(p->env != NULL);

    status_t result = isam_io_close(isam_env_get_io_ops(p->env), p->fd);
    isam_env_file_closed(p->env);
    p->env = NULL;
    p->fd = -1;
    p->record_len = 0;
    return result;
}
