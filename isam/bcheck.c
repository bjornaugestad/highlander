#include "isam.h"
#include "isam_check_internal.h"
#include <inttypes.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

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
    if (!isam_check_pair(isam_io_posix_ops(), path, &error)) {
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
