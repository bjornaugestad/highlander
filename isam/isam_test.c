#include "isam.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#ifdef CHECK_ISAM
static void check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "%s\n", message);
        exit(EXIT_FAILURE);
    }
}

static void check_open_error(struct isam_env *env, const char *path,
    int expected)
{
    status_t result = isam_env_open(env, path);
    int cause = errno;
    check(result == failure, "expected environment open failure");
    check(cause == expected, "unexpected environment errno");
}

static void check_env(void)
{
    char directory[] = "./isam-env-XXXXXX";
    char filename[] = "./isam-file-XXXXXX";
    check(mkdtemp(directory) != NULL, "mkdtemp failed");
    int fd = mkstemp(filename);
    check(fd >= 0, "mkstemp failed");
    check(close(fd) == 0, "close failed");

    struct isam_env *first = isam_env_new();
    struct isam_env *second = isam_env_new();
    check(first != NULL, "first env is NULL");
    check(second != NULL && second != first, "invalid second env");
    check(isam_env_open(first, ".") == success, "open first env");
    check_open_error(second, filename, ENOTDIR);
    check(isam_env_open(second, directory) == success, "open second env");
    check(isam_env_close(second) == success, "close second env");
    check(rmdir(directory) == 0, "rmdir failed");
    check_open_error(second, directory, ENOENT);
    check(isam_env_open(second, ".") == success, "reopen second env");
    check(isam_env_close(second) == success, "close reopened env");
    isam_env_free(second);
    check(isam_env_close(first) == success, "close first env");
    isam_env_free(first);

    status_t result = isam_check(filename);
    check(result == failure && errno == ENOSYS, "existing check file");
    check(unlink(filename) == 0, "unlink failed");
    result = isam_check(filename);
    check(result == failure && errno == ENOENT, "missing check file");
    puts("ISAM environment lifecycle and path validation: OK");
    puts("ISAM check path validation: OK");
}

static void check_schema(void)
{
    struct isam_schema *p = isam_schema_new();
    struct isam_schema *other = isam_schema_new();
    check(p != NULL && other != NULL, "allocate schemas");
    check(p != other, "independent schemas");
    check(isam_schema_get_min_len(p) == 0, "initial min length");
    check(isam_schema_get_max_len(p) == 0, "initial max length");
    check(isam_schema_set_record_lengths(p, 32, 32) == success,
        "set fixed lengths");
    check(isam_schema_get_min_len(p) == 32, "fixed min length");
    check(isam_schema_get_max_len(p) == 32, "fixed max length");
    check(isam_schema_set_record_lengths(p, 16, 128) == success,
        "set variable lengths");
    check(isam_schema_get_min_len(p) == 16, "variable min length");
    check(isam_schema_get_max_len(p) == 128, "variable max length");
    check(isam_schema_get_min_len(other) == 0, "independent min length");
    check(isam_schema_get_max_len(other) == 0, "independent max length");
    isam_schema_free(other);
    isam_schema_free(p);
    puts("ISAM schema lifecycle and record lengths: OK");
}

int main(void)
{
    check_env();
    check_schema();
    return EXIT_SUCCESS;
}
#endif
