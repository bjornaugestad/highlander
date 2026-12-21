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
    struct isam_schema *p = isam_schema_new(32, 32);
    struct isam_schema *other = isam_schema_new(16, 128);
    check(p != NULL && other != NULL, "allocate schemas");
    check(p != other, "independent schemas");
    check(isam_schema_get_min_len(p) == 32, "fixed min length");
    check(isam_schema_get_max_len(p) == 32, "fixed max length");
    check(isam_schema_get_min_len(other) == 16, "variable min length");
    check(isam_schema_get_max_len(other) == 128, "variable max length");
    isam_schema_free(other);
    isam_schema_free(p);
    puts("ISAM schema lifecycle and record lengths: OK");
}

static void check_schema_indexes(void)
{
    struct isam_schema *p = isam_schema_new(32, 32);
    struct isam_schema *other = isam_schema_new(32, 32);
    check(p != NULL && other != NULL, "allocate index schemas");
    struct isam_index_def *indexes[ISAM_MAX_INDEXES];

    for (uint32_t i = 0; i < ISAM_MAX_INDEXES; i++) {
        check(isam_schema_get_index(p, i) == NULL, "empty index slot");
        check(isam_schema_get_index(other, i) == NULL,
            "empty independent index slot");
    }

    for (uint32_t i = 0; i < ISAM_MAX_INDEXES; i++) {
        uint32_t flags = i % 2 == 0 ? ISAM_INDEX_UNIQUE :
            ISAM_INDEX_DUPLICATES;
        uint32_t id = ISAM_MAX_INDEXES;
        indexes[i] = NULL;
        check(isam_schema_add_index(p, flags, &id, &indexes[i]) == success,
            "add index");
        check(id == i, "index ID");
        check(indexes[i] != NULL, "index pointer");
        for (uint32_t j = 0; j < i; j++)
            check(indexes[i] != indexes[j], "distinct index pointers");

        check(isam_schema_get_index(p, i) == indexes[i], "index lookup");
        check(isam_index_def_get_flags(indexes[i]) == flags, "index flags");
    }

    uint32_t id = ISAM_MAX_INDEXES;
    struct isam_index_def *index = indexes[0];
    status_t result = isam_schema_add_index(p, ISAM_INDEX_UNIQUE,
        &id, &index);
    check(result == failure && errno == ENOSPC, "index capacity");
    check(id == ISAM_MAX_INDEXES && index == indexes[0],
        "index outputs changed on failure");

    for (uint32_t i = 0; i < ISAM_MAX_INDEXES; i++) {
        uint32_t flags = i % 2 == 0 ? ISAM_INDEX_UNIQUE :
            ISAM_INDEX_DUPLICATES;
        check(isam_schema_get_index(p, i) == indexes[i], "stable index");
        check(isam_index_def_get_flags(indexes[i]) == flags,
            "stable index flags");
        check(isam_schema_get_index(other, i) == NULL,
            "independent schema");
    }

    check(isam_schema_add_index(other, ISAM_INDEX_DUPLICATES,
        &id, &index) == success, "add independent index");
    check(id == 0 && index != NULL && index != indexes[0],
        "independent index ID and pointer");
    check(isam_schema_get_index(other, 0) == index,
        "independent index lookup");
    isam_schema_free(p);
    check(isam_index_def_get_flags(index) == ISAM_INDEX_DUPLICATES,
        "independent index lifetime");
    isam_schema_free(other);
    puts("ISAM schema indexes and capacity: OK");
}

int main(void)
{
    check_env();
    check_schema();
    check_schema_indexes();
    return EXIT_SUCCESS;
}
#endif
