#include "isam.h"
#include "isam_env_internal.h"
#include <libgen.h>
#include "isam_check_internal.h"
#include <inttypes.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

/* The CLI has no live owner to exclude writers on its behalf. */
static status_t open_shared(void *context, const char *path,
    enum isam_io_open_mode mode, int *out_fd)
{
    assert(context == NULL && path != NULL && *path != '\0');
    assert(mode == ISAM_IO_OPEN_READONLY && out_fd != NULL);

    (void)context;
    const struct isam_io_ops *ops = isam_io_posix_ops();
    int fd;
    if (!isam_io_open(ops, path, mode, &fd))
        return failure;

    if (!isam_lock_fd(fd, true)) {
        int cause = errno;
        (void)isam_io_close(ops, fd);
        return fail(cause);
    }

    *out_fd = fd;
    return success;
}

static status_t check_base(const char *path, struct isam_check_error *error)
{
    assert(path != NULL && *path != '\0' && error != NULL);

    *error = (struct isam_check_error){"", "open directory", 0, 0};
    char *copy = strdup(path);
    if (copy == NULL)
        return failure;

    struct isam_env *env = isam_env_new();
    status_t opened = env ? isam_env_open_readonly(env, dirname(copy)) : failure;
    int cause = errno;
    free(copy);
    if (!opened) {
        if (env != NULL)
            isam_env_free(env);

        return fail(cause);
    }

    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.open = open_shared;
    status_t result = isam_check_pair(&ops, path, error);
    cause = errno;
    if (!isam_env_close(env) && result) {
        cause = errno;
        *error = (struct isam_check_error){"", "close directory", 0, 0};
        result = failure;
    }

    isam_env_free(env);
    return result ? success : fail(cause);
}

int main(int argc, char *argv[])
{
    assert(argc > 0);
    assert(argv != NULL && argv[0] != NULL);

    if (argc != 2 || *argv[1] == '\0') {
        fprintf(stderr, "Usage: %s basename\n", argv[0]);
        return 2;
    }

    const char *path = argv[1];
    struct isam_check_error error;
    if (!check_base(path, &error)) {
        int cause = errno;
        fprintf(stderr, "%s%s: %s", path, error.suffix, error.reason);
        if (error.page != 0)
            fprintf(stderr, " page=%" PRIu64, error.page);

        if (error.record != 0)
            fprintf(stderr, " record=%" PRIu64, error.record);

        fprintf(stderr, ": %s\n", strerror(cause));
        return EXIT_FAILURE;
    }

    printf("%s: OK\n", path);
    return EXIT_SUCCESS;
}
