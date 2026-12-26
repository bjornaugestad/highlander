/* Run once in a fresh directory. The files remain for inspection. */
#include "isam.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct greeting {
    char text[16];
};

static status_t show(const struct greeting *p)
{
    assert(p != NULL);

    if (!memchr(p->text, '\0', sizeof p->text))
        return fail(EIO);

    return puts(p->text) == EOF ? failure : success;
}

static status_t greet(struct isam_file *file)
{
    assert(file != NULL);

    struct greeting row = { "Hello, world!" };
    uint64_t id;
    size_t len;

    if (!isam_record_insert(file, &row, sizeof row, &id))
        return failure;

    if (!isam_record_get(file, id, &row, sizeof row, &len) || !show(&row))
        return failure;

    row = (struct greeting){ "Hello, boa!" };
    if (!isam_record_update(file, id, &row, sizeof row))
        return failure;

    if (!isam_record_get(file, id, &row, sizeof row, &len) || !show(&row))
        return failure;

    return isam_record_delete(file, id);
}

static struct isam_file *open_files(struct isam_env *env)
{
    assert(env != NULL);

    const size_t size = sizeof(struct greeting);
    struct isam_schema *schema = isam_schema_new(size, size);
    if (schema == NULL)
        return NULL;

    status_t created = isam_file_create(env, "hello", schema);
    int cause = errno;
    isam_schema_free(schema);
    if (!created) {
        errno = cause;
        return NULL;
    }

    return isam_file_open(env, "hello");
}

int main(int argc, char **argv)
{
    if (argc != 2 || !*argv[1]) {
        fprintf(stderr, "Usage: %s directory\n", argv[0]);
        return EXIT_FAILURE;
    }

    struct isam_env *env = isam_env_open(argv[1]);
    if (env == NULL) {
        perror("isam_env_open");
        return EXIT_FAILURE;
    }

    struct isam_file *file = open_files(env);
    status_t ok = failure;
    if (file == NULL)
        perror("open_files");
    else {
        ok = greet(file);
        if (!ok)
            perror("greet");

        if (!isam_file_close(file)) {
            perror("isam_file_close");
            ok = failure;
        }
    }

    if (!isam_env_close(env)) {
        perror("isam_env_close");
        ok = failure;
    }

    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
