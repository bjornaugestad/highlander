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

static void check_open_error(const char *path, int expected,
    struct isam_env *existing)
{
    struct isam_env *out = existing;
    status_t result = isam_env_open(path, &out);
    int cause = errno;
    if (result == success)
        check(isam_env_close(out) == success, "close unexpected env");
    check(result == failure, "expected environment open failure");
    check(cause == expected, "unexpected environment errno");
    check(out == existing, "output changed on failure");
}

static void check_env(void)
{
    char directory[] = "./isam-env-XXXXXX";
    char filename[] = "./isam-file-XXXXXX";
    check(mkdtemp(directory) != NULL, "mkdtemp failed");
    int fd = mkstemp(filename);
    check(fd >= 0, "mkstemp failed");
    check(close(fd) == 0, "close failed");

    struct isam_env *first = NULL;
    struct isam_env *second = NULL;
    check(isam_env_open(".", &first) == success, "open first env");
    check(first != NULL, "first env is NULL");
    check(isam_env_open(directory, &second) == success, "open second env");
    check(second != NULL && second != first, "invalid second env");
    check(isam_env_close(second) == success, "close second env");
    check(rmdir(directory) == 0, "rmdir failed");

    check_open_error(filename, ENOTDIR, first);
    check(unlink(filename) == 0, "unlink failed");
    check_open_error(directory, ENOENT, first);
    check(isam_env_close(first) == success, "close first env");
    puts("ISAM environment lifecycle and path validation: OK");
}

int main(void)
{
    check_env();
    return EXIT_SUCCESS;
}
#endif
