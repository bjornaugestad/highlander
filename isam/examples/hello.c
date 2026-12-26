/* Run in a dedicated directory. The files can be reused. */
#include "isam.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct greeting {
    uint64_t id;
    char text[16];
};

static _Noreturn void die(const char *what)
{
    assert(what != NULL);

    perror(what);
    exit(EXIT_FAILURE);
}

static void show(const struct greeting *p, uint64_t slot)
{
    assert(p != NULL);
    assert(slot > 0);

    if (!memchr(p->text, '\0', sizeof p->text)) {
        errno = EIO;
        die("unterminated greeting");
    }

    if (printf("id=%" PRIu64 " slot=%" PRIu64 " %s\n", p->id, slot, p->text) < 0)
        die("printf");
}

static void greet(struct isam_file *file)
{
    assert(file != NULL);

    struct greeting row = { .text = "Hello, world!" };
    uint64_t slot;

    if (!isam_unique_id(file, &row.id))
        die("isam_unique_id");

    if (!isam_record_insert(file, &row, &slot))
        die("isam_record_insert");

    if (!isam_record_get(file, slot, &row))
        die("isam_record_get");

    show(&row, slot);
    row = (struct greeting){ .id = row.id, .text = "Hello, boa!" };
    if (!isam_record_update(file, slot, &row))
        die("isam_record_update");

    if (!isam_record_get(file, slot, &row))
        die("isam_record_get");

    show(&row, slot);
    if (!isam_record_delete(file, slot))
        die("isam_record_delete");
}

static struct isam_file *open_files(struct isam_env *env)
{
    assert(env != NULL);

    const size_t size = sizeof(struct greeting);
    struct isam_file *file = isam_file_open(env, "hello");
    if (file == NULL) {
        const struct isam_error *error = isam_last_error(env);
        if (errno != ENOENT || !error || error->component != ISAM_COMPONENT_DAT)
            die("isam_file_open");

        struct isam_schema *schema = isam_schema_new(size, size);
        if (schema == NULL)
            die("isam_schema_new");

        file = isam_file_build(env, "hello", schema);
        if (file == NULL)
            die("isam_file_build");

        isam_schema_free(schema);
    }

    const struct isam_schema *schema = isam_file_get_schema(file);
    if (isam_schema_get_min_len(schema) != size ||
        isam_schema_get_max_len(schema) != size) {
        errno = EINVAL;
        die("unexpected greeting size");
    }

    return file;
}

int main(int argc, char **argv)
{
    if (argc != 2 || !*argv[1]) {
        fprintf(stderr, "Usage: %s directory\n", argv[0]);
        return EXIT_FAILURE;
    }

    struct isam_env *env = isam_env_open(argv[1]);
    if (env == NULL)
        die("isam_env_open");

    struct isam_file *file = open_files(env);
    greet(file);
    if (!isam_file_close(file))
        die("isam_file_close");

    if (!isam_env_close(env))
        die("isam_env_close");

    if (fflush(stdout) == EOF)
        die("fflush");

    return EXIT_SUCCESS;
}
