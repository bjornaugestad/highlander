#define _GNU_SOURCE
#include "isam_handle_internal.h"
#include "isam.h"
#include "isam_check_internal.h"
#include <assert.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef CHECK_ISAM

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d errno=%d: %s\n", __func__, __LINE__, \
            errno, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

/* One operation at a time. Let cleanup calls through after the fault. */
enum call {
    CALLOC, MALLOC, STRDUP, ASPRINTF, KEY_CREATE, SET_SPECIFIC,
    FSTAT, FSYNC, FLOCK, CLOSE
};
static enum call target;
static size_t remaining;

#define EXPECT_FAILURE(call, nth, error, expr) do { \
    target = (call); \
    remaining = (nth); \
    errno = 0; \
    CHECK(!(expr)); \
    CHECK(remaining == 0 && errno == (error)); \
} while (0)

static bool inject(enum call call)
{
    assert(call >= CALLOC && call <= CLOSE);

    if (remaining == 0 || call != target || --remaining != 0)
        return false;

    errno = call >= FSTAT ? EIO : ENOMEM;
    return true;
}

void *__real_calloc(size_t, size_t);
void *__real_malloc(size_t);
char *__real_strdup(const char *);
int __real_fstat(int, struct stat *);
int __real_fsync(int);
int __real_flock(int, int);
int __real_close(int);
int __real_pthread_key_create(pthread_key_t *, void (*)(void *));
int __real_pthread_setspecific(pthread_key_t, const void *);

void *__wrap_calloc(size_t, size_t);
void *__wrap_malloc(size_t);
char *__wrap_strdup(const char *);
int __wrap_asprintf(char **, const char *, ...);
int __wrap_fstat(int, struct stat *);
int __wrap_fsync(int);
int __wrap_flock(int, int);
int __wrap_close(int);
int __wrap_pthread_key_create(pthread_key_t *, void (*)(void *));
int __wrap_pthread_setspecific(pthread_key_t, const void *);

int __wrap_pthread_key_create(pthread_key_t *key, void (*destroy)(void *))
{
    assert(key != NULL);

    return inject(KEY_CREATE) ? EAGAIN : __real_pthread_key_create(key, destroy);
}

int __wrap_pthread_setspecific(pthread_key_t key, const void *value)
{
    assert(value != NULL);

    return inject(SET_SPECIFIC) ? ENOMEM : __real_pthread_setspecific(key, value);
}

void *__wrap_calloc(size_t count, size_t size)
{
    return inject(CALLOC) ? NULL : __real_calloc(count, size);
}

void *__wrap_malloc(size_t size)
{
    return inject(MALLOC) ? NULL : __real_malloc(size);
}

char *__wrap_strdup(const char *s)
{
    assert(s != NULL);

    return inject(STRDUP) ? NULL : __real_strdup(s);
}

int __wrap_asprintf(char **path, const char *format, ...)
{
    assert(path != NULL);
    assert(format != NULL);

    if (inject(ASPRINTF))
        return -1;

    va_list args;
    va_start(args, format);
    int result = vasprintf(path, format, args);
    va_end(args);
    return result;
}

int __wrap_fstat(int fd, struct stat *st)
{
    assert(fd >= 0);
    assert(st != NULL);

    return inject(FSTAT) ? -1 : __real_fstat(fd, st);
}

int __wrap_fsync(int fd)
{
    assert(fd >= 0);

    return inject(FSYNC) ? -1 : __real_fsync(fd);
}

int __wrap_flock(int fd, int op)
{
    assert(fd >= 0);

    return inject(FLOCK) ? -1 : __real_flock(fd, op);
}

int __wrap_close(int fd)
{
    assert(fd >= 0);

    /* Linux releases the descriptor even on a late I/O error. */
    int result = __real_close(fd);
    if (inject(CLOSE)) {
        CHECK(result == 0);
        return -1;
    }

    return result;
}

static void check_context(const struct isam_env *env,
    enum isam_io_operation operation,
    enum isam_component component)
{
    assert(env != NULL && operation != ISAM_IO_NONE);

    const struct isam_error *e = isam_last_error(env);
    CHECK(e && e->cause == EIO && e->operation == operation && e->component == component);
    CHECK(e->offset == -1);
}

static void check_posix(const char *path)
{
    assert(path != NULL);

    const struct isam_io_ops *ops = isam_io_posix_ops();
    int fd = -1;
    off_t size = -1;
    EXPECT_FAILURE(FSTAT, 1, EIO,
        isam_io_open(ops, path, ISAM_IO_OPEN_READONLY, &fd));
    CHECK(fd == -1);
    CHECK(isam_io_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd));
    EXPECT_FAILURE(FSTAT, 1, EIO, isam_io_get_size(ops, fd, &size));
    CHECK(size == -1);
    EXPECT_FAILURE(FSYNC, 1, EIO, isam_io_sync(ops, fd));
    EXPECT_FAILURE(CLOSE, 1, EIO, isam_io_close(ops, fd));
}

static void check_handles(const char *path)
{
    assert(path != NULL && *path != '\0');

    isam_schema_free(NULL);
    EXPECT_FAILURE(CALLOC, 1, ENOMEM, isam_env_open(path));
    EXPECT_FAILURE(STRDUP, 1, ENOMEM, isam_env_open(path));
    struct isam_env *env = isam_env_open(path);
    CHECK(env != NULL);
    CHECK(!isam_file_open(env, "absent") && errno == ENOENT);
    const struct isam_error *error = isam_last_error(env);
    CHECK(error && error->cause == ENOENT && error->operation == ISAM_IO_OPEN);
    CHECK(error->component == ISAM_COMPONENT_DAT);
    static const struct isam_table_spec table = {
        .name = "test", .min_len = 4, .max_len = 4,
        .indexes[2] = { .flags = ISAM_INDEX_UNIQUE,
            .parts = {{ .part_len = 4, .key_type = ISAM_KEY_UINT }} }
    };
    for (size_t i = 1; i <= 3; i++) {
        EXPECT_FAILURE(CALLOC, i, ENOMEM, isam_file_build_from_spec(env, &table));
        CHECK(isam_last_error(env) == NULL);
    }

    EXPECT_FAILURE(CALLOC, 1, ENOMEM, isam_file_open(env, "test"));
    CHECK(isam_last_error(env) == NULL);

    struct isam_file *file = isam_file_open(env, "test");
    CHECK(file != NULL);
    EXPECT_FAILURE(CALLOC, 1, ENOMEM,
        isam_cursor_open(file, ISAM_INDEX_PHYSICAL, ISAM_CURSOR_ASCENDING));
    struct isam_cursor *cursor = isam_cursor_open(file, ISAM_INDEX_PHYSICAL,
        ISAM_CURSOR_ASCENDING);
    CHECK(cursor != NULL);
    CHECK(!isam_file_close(file) && errno == EBUSY);
    CHECK(isam_cursor_close(cursor));
    EXPECT_FAILURE(CLOSE, 1, EIO, isam_file_close(file));
    check_context(env, ISAM_IO_CLOSE, ISAM_COMPONENT_IDX);
    EXPECT_FAILURE(CLOSE, 1, EIO, isam_env_close(env));

    env = isam_env_open_readonly(path);
    CHECK(env && isam_env_is_readonly(env));
    file = isam_file_open(env, "test");
    CHECK(file && isam_file_close(file));
    CHECK(isam_env_close(env));
}

int main(void)
{
    const struct isam_io_ops *ops = isam_io_posix_ops();
    struct isam_check_error error;
    char directory[] = "./isam-wrap-XXXXXX";
    char base[sizeof directory + sizeof "/test"];
    char dat[sizeof base + sizeof ".dat"], idx[sizeof base + sizeof ".idx"];
    CHECK(mkdtemp(directory) != NULL);
    CHECK(snprintf(base, sizeof base, "%s/test", directory) > 0);
    CHECK(snprintf(dat, sizeof dat, "%s.dat", base) > 0);
    CHECK(snprintf(idx, sizeof idx, "%s.idx", base) > 0);

    EXPECT_FAILURE(CALLOC, 1, ENOMEM, isam_env_new());
    EXPECT_FAILURE(KEY_CREATE, 1, EAGAIN, isam_env_new());
    EXPECT_FAILURE(CALLOC, 1, ENOMEM, isam_file_new());
    EXPECT_FAILURE(CALLOC, 1, ENOMEM, isam_schema_new(4, 4));
    struct isam_env *env = isam_env_new();
    struct isam_file *file = isam_file_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    CHECK(env != NULL && file != NULL && schema != NULL);
    /* Missing storage for a diagnostic must not replace the actual error. */
    EXPECT_FAILURE(MALLOC, 1, ENOENT, isam_env_bind(env, dat));
    CHECK(!isam_last_error(env));
    EXPECT_FAILURE(SET_SPECIFIC, 1, ENOENT, isam_env_bind(env, dat));
    CHECK(!isam_last_error(env));
    EXPECT_FAILURE(FLOCK, 1, EIO, isam_env_bind_readonly(env, directory));
    check_context(env, ISAM_IO_LOCK, ISAM_COMPONENT_DIR);
    EXPECT_FAILURE(STRDUP, 1, ENOMEM, isam_env_bind(env, directory));
    CHECK(!isam_last_error(env));
    CHECK(isam_env_bind(env, directory));

    uint32_t index_id = 77;
    EXPECT_FAILURE(CALLOC, 1, ENOMEM,
        isam_schema_add_index(schema, ISAM_INDEX_UNIQUE, &index_id));
    CHECK(index_id == 77);
    EXPECT_FAILURE(CALLOC, 1, ENOMEM,
        isam_schema_add_primary(schema, ISAM_INDEX_UNIQUE));
    CHECK(isam_schema_add_primary(schema, ISAM_INDEX_UNIQUE));
    CHECK(isam_schema_add_index_part(schema, 1, 0, 4, ISAM_KEY_BYTES));

    for (size_t i = 1; i <= 2; i++) {
        EXPECT_FAILURE(ASPRINTF, i, ENOMEM,
            isam_file_build(env, "test", schema));
        CHECK(access(dat, F_OK) == -1 && errno == ENOENT);
        CHECK(access(idx, F_OK) == -1 && errno == ENOENT);
    }

    EXPECT_FAILURE(CALLOC, 1, ENOMEM, isam_file_build(env, "test", schema));
    for (size_t i = 1; i <= 4; i++) {
        EXPECT_FAILURE(FSTAT, i, EIO, isam_file_build(env, "test", schema));
        check_context(env, i <= 2 ? ISAM_IO_IDENTIFY : ISAM_IO_SIZE,
            i % 2 ? ISAM_COMPONENT_DAT : ISAM_COMPONENT_IDX);
        CHECK(access(dat, F_OK) == -1 && errno == ENOENT);
        CHECK(access(idx, F_OK) == -1 && errno == ENOENT);
    }

    for (size_t i = 1; i <= 2; i++) {
        EXPECT_FAILURE(FLOCK, i, EIO, isam_file_build(env, "test", schema));
        check_context(env, ISAM_IO_LOCK, i == 1 ? ISAM_COMPONENT_DAT : ISAM_COMPONENT_IDX);
        CHECK(access(dat, F_OK) == -1 && errno == ENOENT);
        CHECK(access(idx, F_OK) == -1 && errno == ENOENT);
    }

    struct isam_file *built = isam_file_build(env, "test", schema);
    CHECK(built != NULL);
    CHECK(isam_file_get_schema(built) != schema);
    CHECK(isam_schema_get_index(isam_file_get_schema(built), 1) != NULL);
    CHECK(isam_file_close(built));
    for (size_t i = 1; i <= 2; i++) {
        EXPECT_FAILURE(ASPRINTF, i, ENOMEM, isam_file_bind(file, env, "test"));
        EXPECT_FAILURE(ASPRINTF, i, ENOMEM, isam_check_pair(ops, base, &error));
    }

    for (size_t i = 1; i <= 4; i++) {
        EXPECT_FAILURE(FSTAT, i, EIO, isam_file_bind(file, env, "test"));
        check_context(env, i <= 2 ? ISAM_IO_IDENTIFY : ISAM_IO_SIZE,
            i % 2 ? ISAM_COMPONENT_DAT : ISAM_COMPONENT_IDX);
    }

    for (size_t i = 1; i <= 2; i++) {
        EXPECT_FAILURE(FLOCK, i, EIO, isam_file_bind(file, env, "test"));
        check_context(env, ISAM_IO_LOCK, i == 1 ? ISAM_COMPONENT_DAT : ISAM_COMPONENT_IDX);
    }

    EXPECT_FAILURE(CALLOC, 1, ENOMEM, isam_file_bind(file, env, "test"));
    EXPECT_FAILURE(MALLOC, 1, ENOMEM, isam_file_bind(file, env, "test"));
    CHECK(isam_file_bind(file, env, "test"));
    CHECK(isam_file_unbind(file));
    for (size_t i = 1; i <= 4; i++) {
        CHECK(isam_file_bind(file, env, "test"));
        EXPECT_FAILURE(CLOSE, i, EIO, isam_file_unbind(file));
        check_context(env, ISAM_IO_CLOSE, i % 2 ? ISAM_COMPONENT_IDX : ISAM_COMPONENT_DAT);
    }

    /* Schema, record bitset and page bitset. */
    for (size_t i = 1; i <= 3; i++)
        EXPECT_FAILURE(CALLOC, i, ENOMEM, isam_check_pair(ops, base, &error));

    check_posix(dat);
    CHECK(isam_check_pair(ops, base, &error));
    EXPECT_FAILURE(CLOSE, 1, EIO, isam_env_unbind(env));
    check_context(env, ISAM_IO_CLOSE, ISAM_COMPONENT_DIR);
    CHECK(isam_env_bind_readonly(env, directory));
    CHECK(isam_env_unbind(env));
    isam_file_free(file);
    isam_env_free(env);
    isam_schema_free(schema);
    check_handles(directory);
    CHECK(unlink(dat) == 0);
    CHECK(unlink(idx) == 0);
    CHECK(rmdir(directory) == 0);
    puts("ISAM wrapped allocation and POSIX failures: OK");
    return EXIT_SUCCESS;
}

#endif
