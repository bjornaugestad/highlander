/* Run once in a fresh directory. The two files remain for inspection. */
#include "isam.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

struct greeting {
    char text[16];
};

static status_t show(struct isam_file *file, uint64_t id)
{
    assert(file != NULL && id > 0);

    struct greeting row;
    size_t len;
    if (!isam_record_get(file, id, &row, sizeof row, &len))
        return failure;

    if (len != sizeof row)
        return fail(EIO);

    if (printf("%.*s\n", (int)sizeof row.text, row.text) < 0)
        return failure;

    return success;
}

static status_t greet(struct isam_file *file)
{
    assert(file != NULL);

    const struct greeting first = { "Hello, world!" };
    const struct greeting second = { "Hello, boa!" };
    uint64_t id;
    if (!isam_record_insert(file, &first, sizeof first, &id))
        return failure;

    if (!show(file, id))
        return failure;

    if (!isam_record_update(file, id, &second, sizeof second))
        return failure;

    if (!show(file, id))
        return failure;

    if (!isam_record_delete(file, id))
        return failure;

    struct greeting row;
    size_t len;
    if (isam_record_get(file, id, &row, sizeof row, &len))
        return fail(EIO);

    return errno == ENOENT ? success : failure;
}

int main(int argc, char **argv)
{
    if (argc != 2 || !*argv[1]) {
        fprintf(stderr, "Usage: %s directory\n", argv[0]);
        return EXIT_FAILURE;
    }

    int rc = EXIT_FAILURE;
    struct isam_env *env = isam_env_new();
    if (!env) {
        perror("isam_env_new");
        return rc;
    }

    if (!isam_env_open(env, argv[1])) {
        perror("isam_env_open");
        goto free_env;
    }

    const size_t size = sizeof(struct greeting);
    struct isam_schema *schema = isam_schema_new(size, size);
    if (!schema) {
        perror("isam_schema_new");
        goto close_env;
    }

    if (!isam_file_create(env, "hello", schema)) {
        perror("isam_file_create");
        isam_schema_free(schema);
        goto close_env;
    }

    isam_schema_free(schema);
    struct isam_file *file = isam_file_new();
    if (!file) {
        perror("isam_file_new");
        goto close_env;
    }

    if (!isam_file_open(file, env, "hello")) {
        perror("isam_file_open");
        goto free_file;
    }

    if (!greet(file))
        perror("greet");
    else
        rc = EXIT_SUCCESS;

    if (!isam_file_close(file)) {
        perror("isam_file_close");
        rc = EXIT_FAILURE;
    }

free_file:
    isam_file_free(file);
close_env:
    if (!isam_env_close(env)) {
        perror("isam_env_close");
        rc = EXIT_FAILURE;
    }

free_env:
    isam_env_free(env);
    return rc;
}
