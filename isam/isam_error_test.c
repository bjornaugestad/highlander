#include "isam_handle_internal.h"
#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include "isam_dat.h"
#include <pthread.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#ifdef CHECK_ISAM

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d errno=%d: %s\n", __func__, __LINE__, \
            errno, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static void expect(const struct isam_env *env, int cause,
    enum isam_io_operation operation,
    enum isam_component component, off_t offset)
{
    assert(env != NULL && cause > 0 && offset >= -1);

    CHECK(errno == cause);
    const struct isam_error *e = isam_last_error(env);
    CHECK(e && e->cause == cause && e->operation == operation && e->component == component);
    CHECK(e->offset == offset && errno == cause);
    errno = EDOM;
    CHECK(isam_last_error(env) == e && errno == EDOM);
}

/* Use real files. Only the calling worker injects these faults. */
static _Thread_local int bad_read = -1;
static _Thread_local int bad_write = -1;
static _Thread_local bool interrupt;
static _Thread_local bool short_io;
static _Thread_local bool zero_io;
static _Thread_local bool bad_close;

static status_t read_at(void *context, int fd, off_t offset,
    void *dest, size_t len, size_t *count)
{
    assert(!context && fd >= 0 && offset >= 0 && dest && len && count);

    if (fd == bad_read) {
        if (interrupt) {
            interrupt = false;
            return fail(EINTR);
        }

        if (zero_io) {
            *count = 0;
            return success;
        }

        if (!short_io)
            return fail(EACCES);

        short_io = false;
        len = 1;
    }

    return isam_io_posix_ops()->read_at(context, fd, offset, dest, len, count);
}

static status_t write_at(void *context, int fd, off_t offset,
    const void *src, size_t len, size_t *count)
{
    assert(!context && fd >= 0 && offset >= 0 && src && len && count);

    if (fd == bad_write) {
        if (!short_io)
            return fail(ENOSPC);

        short_io = false;
        len = 1;
    }

    return isam_io_posix_ops()->write_at(context, fd, offset, src, len, count);
}

static status_t close_fd(void *context, int fd)
{
    assert(!context && fd >= 0);

    CHECK(isam_io_posix_ops()->close(context, fd));
    return bad_close ? fail(EBADF) : success;
}

static status_t fail_sync(void *context, int fd)
{
    assert(!context && fd >= 0);

    (void)context;
    (void)fd;
    return fail(EIO);
}

struct worker {
    struct isam_file *file;
    pthread_barrier_t *gate;
    bool writer;
};

static void *run(void *arg)
{
    struct worker *p = arg;
    assert(p && p->file && p->gate);

    struct isam_env *env = p->file->env;

    CHECK(isam_last_error(env) == NULL);
    uint64_t id = 77;
    if (p->writer) {
        bad_write = p->file->dat_fd;
        short_io = true;
        CHECK(!isam_record_update(p->file, 1, "test", 4));
    } else {
        bad_read = p->file->idx_fd;
        interrupt = true;
        CHECK(!isam_record_insert(p->file, "test", 4, &id));
    }

    int rc = pthread_barrier_wait(p->gate);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
    if (p->writer)
        expect(env, ENOSPC, ISAM_IO_WRITE, ISAM_COMPONENT_DAT, ISAM_DAT_PREFIX_LEN + 2);
    else
        expect(env, EACCES, ISAM_IO_READ, ISAM_COMPONENT_IDX, 4096);

    CHECK(id == 77 && !interrupt && !short_io);
    return NULL;
}

static void check_workers(struct isam_file *a, struct isam_file *b)
{
    assert(a && b && a != b);

    pthread_barrier_t gate;
    CHECK(pthread_barrier_init(&gate, NULL, 2) == 0);
    struct worker reader = { a, &gate, false };
    struct worker writer = { b, &gate, true };
    pthread_t first, second;
    CHECK(pthread_create(&first, NULL, run, &reader) == 0);
    CHECK(pthread_create(&second, NULL, run, &writer) == 0);
    CHECK(pthread_join(first, NULL) == 0);
    CHECK(pthread_join(second, NULL) == 0);
    CHECK(pthread_barrier_destroy(&gate) == 0);
}

/* Both workers use both environments in opposite order. Synchronize
 * before either worker rechecks its diagnostics. */
struct pair {
    struct isam_env *a;
    struct isam_env *b;
    pthread_barrier_t *gate;
    bool reverse;
};

static void *cross(void *arg)
{
    struct pair *p = arg;
    assert(p && p->a && p->b && p->gate);

    struct isam_env *a = p->reverse ? p->b : p->a;
    struct isam_env *b = p->reverse ? p->a : p->b;
    CHECK(!isam_last_error(a) && !isam_last_error(b));
    struct isam_file *file = isam_file_new();
    CHECK(file);
    CHECK(!isam_file_bind(file, a, "missing") && errno == ENOENT);
    const struct isam_error *first = isam_last_error(a);
    CHECK(first && first->cause == ENOENT);
    CHECK(!isam_check(b, ".") && errno == EINVAL);
    int rc = pthread_barrier_wait(p->gate);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
    errno = ERANGE;
    CHECK(isam_last_error(a) == first && first->cause == ENOENT);
    const struct isam_error *second = isam_last_error(b);
    CHECK(second && second != first && second->cause == EINVAL);
    CHECK(errno == ERANGE);
    CHECK(isam_file_bind(file, a, "a"));
    CHECK(!isam_last_error(a) && isam_last_error(b) == second);
    CHECK(isam_file_unbind(file));
    isam_file_free(file);
    CHECK(second->cause == EINVAL);
    return NULL;
}

/* Destroy a quiescent environment while its former caller is alive. */
static void *destroy_env(void *arg)
{
    assert(arg != NULL);

    CHECK(!isam_last_error(arg));
    isam_env_free(arg);
    return NULL;
}

static void check_instances(struct isam_env *a)
{
    assert(a != NULL);

    CHECK(!isam_check(a, "missing") && errno == ENOENT);
    const struct isam_error *saved = isam_last_error(a);
    CHECK(saved && saved->cause == ENOENT);
    struct isam_env *b = isam_env_new();
    CHECK(b && !isam_last_error(b));
    CHECK(!isam_env_bind(b, "."));
    expect(b, EBUSY, ISAM_IO_LOCK, ISAM_COMPONENT_DIR, -1);
    CHECK(isam_last_error(a) == saved && saved->cause == ENOENT);
    CHECK(isam_env_bind_readonly(b, "other") && !isam_last_error(b));
    CHECK(!isam_check(b, ".") && errno == EINVAL);
    struct isam_schema *schema = isam_schema_new(4, 4);
    CHECK(schema && isam_schema_add_primary(schema, ISAM_INDEX_UNIQUE));
    CHECK(!isam_schema_add_primary(schema, ISAM_INDEX_UNIQUE) && errno == EEXIST);
    isam_schema_free(schema);
    CHECK(isam_last_error(a) == saved && saved->cause == ENOENT);
    CHECK(isam_last_error(b) && isam_last_error(b)->cause == EINVAL);

    pthread_barrier_t gate;
    CHECK(pthread_barrier_init(&gate, NULL, 2) == 0);
    for (size_t i = 0; i < 4; i++) {
        struct pair one = {a, b, &gate, false};
        struct pair two = {a, b, &gate, true};
        pthread_t t1, t2;
        CHECK(pthread_create(&t1, NULL, cross, &one) == 0);
        CHECK(pthread_create(&t2, NULL, cross, &two) == 0);
        CHECK(pthread_join(t1, NULL) == 0);
        CHECK(pthread_join(t2, NULL) == 0);
    }

    CHECK(pthread_barrier_destroy(&gate) == 0);
    CHECK(isam_last_error(b) && isam_last_error(b)->cause == EINVAL);
    CHECK(isam_env_unbind(b) && !isam_last_error(b));
    CHECK(!isam_check(b, "missing") && errno == ENOENT);
    CHECK(isam_last_error(b) && isam_last_error(b)->cause == ENOENT);
    pthread_t owner;
    CHECK(pthread_create(&owner, NULL, destroy_env, b) == 0);
    CHECK(pthread_join(owner, NULL) == 0);

    for (size_t i = 0; i < 64; i++) {
        b = isam_env_new();
        CHECK(b && !isam_last_error(b));
        CHECK(!isam_env_bind(b, ".") && errno == EBUSY);
        CHECK(isam_last_error(b) && isam_last_error(b)->cause == EBUSY);
        isam_env_free(b);
    }

    CHECK(isam_last_error(a) == saved && saved->cause == ENOENT);
    puts("ISAM diagnostics across environments, workers and reuse: OK");
}

int main(void)
{
    alarm(60);
    char dir[] = "./isam-error-XXXXXX";
    CHECK(mkdtemp(dir) && chdir(dir) == 0);
    struct isam_env *env = isam_env_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    struct isam_file *a = isam_file_new();
    struct isam_file *b = isam_file_new();
    CHECK(env && schema && a && b);
    CHECK(isam_last_error(env) == NULL);
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.read_at = read_at;
    ops.write_at = write_at;
    ops.sync = fail_sync;
    ops.close = close_fd;
    isam_env_set_io_ops(env, &ops);
    CHECK(!isam_env_bind(env, "missing"));
    expect(env, ENOENT, ISAM_IO_OPEN, ISAM_COMPONENT_DIR, -1);
    CHECK(isam_env_bind(env, ".") && !isam_last_error(env));
    CHECK(isam_file_create(env, "a", schema));
    CHECK(!isam_file_create(env, "a", schema));
    expect(env, EEXIST, ISAM_IO_CREATE, ISAM_COMPONENT_DAT, -1);
    CHECK(link("a.dat", "half.dat") == 0);
    bad_close = true;
    CHECK(!isam_file_bind(a, env, "half"));
    expect(env, ENOENT, ISAM_IO_OPEN, ISAM_COMPONENT_IDX, -1);
    CHECK(link("a.dat", "half.idx") == 0);
    CHECK(!isam_file_bind(a, env, "half") && errno == EIO);
    CHECK(!isam_last_error(env));
    CHECK(unlink("half.idx") == 0);
    bad_close = false;
    CHECK(unlink("half.dat") == 0);
    CHECK(link("a.idx", "half.idx") == 0);
    CHECK(!isam_file_create(env, "half", schema));
    expect(env, EEXIST, ISAM_IO_CREATE, ISAM_COMPONENT_IDX, -1);
    CHECK(access("half.dat", F_OK) == -1 && errno == ENOENT);
    CHECK(unlink("half.idx") == 0);
    CHECK(isam_file_create(env, "b", schema));
    CHECK(mkdir("other", 0700) == 0);
    CHECK(isam_file_create(env, "other/a", schema));
    check_instances(env);
    CHECK(unlink("other/a.dat") == 0 && unlink("other/a.idx") == 0);
    CHECK(rmdir("other") == 0);
    CHECK(isam_file_bind(a, env, "a") && isam_file_bind(b, env, "b"));
    uint64_t id;
    CHECK(isam_record_insert(b, "data", 4, &id) && id == 1);
    struct isam_cursor *cursor = isam_cursor_new();
    CHECK(cursor && isam_cursor_bind(cursor, b, ISAM_INDEX_PHYSICAL,
        ISAM_CURSOR_ASCENDING));
    bad_read = b->dat_fd;
    CHECK(!isam_cursor_first(cursor));
    expect(env, EACCES, ISAM_IO_READ, ISAM_COMPONENT_DAT, ISAM_DAT_PREFIX_LEN);
    bad_read = -1;
    CHECK(isam_cursor_first(cursor) && !isam_last_error(env));
    CHECK(isam_cursor_unbind(cursor));
    isam_cursor_free(cursor);

    CHECK(!isam_check(env, "absent"));
    int cause = errno;
    check_workers(a, b);
    CHECK(cause == ENOENT);
    CHECK(isam_last_error(env) && isam_last_error(env)->operation == ISAM_IO_OPEN);
    CHECK(isam_last_error(env)->component == ISAM_COMPONENT_DAT);

    bad_read = a->dat_fd;
    interrupt = short_io = true;
    CHECK(!isam_unique_id(a, &id));
    expect(env, EACCES, ISAM_IO_READ, ISAM_COMPONENT_DAT, 1);
    zero_io = true;
    CHECK(!isam_unique_id(a, &id));
    expect(env, EIO, ISAM_IO_READ, ISAM_COMPONENT_DAT, 0);
    bad_read = -1;
    zero_io = false;
    char data[4];
    size_t len;
    CHECK(!isam_record_get(a, 42, data, sizeof data, &len));
    CHECK(errno == ENOENT && !isam_last_error(env));
    CHECK(!isam_unique_id(a, &id));
    expect(env, EIO, ISAM_IO_SYNC, ISAM_COMPONENT_DAT, -1);
    bad_close = true;
    CHECK(!isam_file_unbind(b));
    expect(env, EBADF, ISAM_IO_CLOSE, ISAM_COMPONENT_IDX, -1);
    bad_close = false;
    CHECK(isam_file_unbind(a) && !isam_last_error(env));
    CHECK(isam_env_unbind(env));
    isam_file_free(a);
    isam_file_free(b);
    isam_schema_free(schema);
    isam_env_free(env);
    CHECK(unlink("a.dat") == 0 && unlink("a.idx") == 0);
    CHECK(unlink("b.dat") == 0 && unlink("b.idx") == 0);
    CHECK(chdir("..") == 0 && rmdir(dir) == 0);
    puts("ISAM thread-local I/O diagnostics and original errno: OK");
    return 0;
}

#endif
