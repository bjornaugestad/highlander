#include "isam.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    assert(argc > 0);
    assert(argv != NULL && argv[0] != NULL);

    if (argc != 2 || *argv[1] == '\0') {
        fprintf(stderr, "Usage: %s file\n", argv[0]);
        return 2;
    }

    const char *path = argv[1];
    if (!isam_check(path)) {
        perror(path);
        return EXIT_FAILURE;
    }

    printf("%s: OK\n", path);
    return EXIT_SUCCESS;
}
