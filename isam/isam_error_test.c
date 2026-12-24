#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include "isam_dat.h"
#include <pthread.h>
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

static void expect(int cause, enum isam_io_operation operation,
    enum isam_component component, off_t offset)
{
    assert(cause > 0 && offset >= -1);

    CHECK(errno == cause);
    const struct isam_error *e = isam_last_error();
    CHECK(e && e->operation == operation && e->component == component);
    CHECK(e->offset == offset && errno == cause);
    errno = EDOM;
    CHECK(isam_last_error() == e && errno == EDOM);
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

    CHECK(isam_last_error() == NULL);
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
        expect(ENOSPC, ISAM_IO_WRITE, ISAM_COMPONENT_DAT, ISAM_DAT_PREFIX_LEN + 2);
    else
        expect(EACCES, ISAM_IO_READ, ISAM_COMPONENT_IDX, 0);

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

int main(void)
{
    alarm(60);
    char dir[] = "./isam-error-XXXXXX";
    CHECK(mkdtemp(dir) && chdir(dir) == 0);
    CHECK(isam_last_error() == NULL);
    struct isam_env *env = isam_env_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    struct isam_file *a = isam_file_new();
    struct isam_file *b = isam_file_new();
    CHECK(env && schema && a && b);
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.read_at = read_at;
    ops.write_at = write_at;
    ops.sync = fail_sync;
    ops.close = close_fd;
    isam_env_set_io_ops(env, &ops);
    CHECK(!isam_env_open(env, "missing"));
    expect(ENOENT, ISAM_IO_OPEN, ISAM_COMPONENT_DIR, -1);
    CHECK(isam_env_open(env, ".") && !isam_last_error());
    CHECK(isam_file_create(env, "a", schema));
    CHECK(!isam_file_create(env, "a", schema));
    expect(EEXIST, ISAM_IO_CREATE, ISAM_COMPONENT_DAT, -1);
    CHECK(link("a.dat", "half.dat") == 0);
    bad_close = true;
    CHECK(!isam_file_open(a, env, "half"));
    expect(ENOENT, ISAM_IO_OPEN, ISAM_COMPONENT_IDX, -1);
    CHECK(link("a.dat", "half.idx") == 0);
    CHECK(!isam_file_open(a, env, "half") && errno == EIO);
    CHECK(!isam_last_error());
    CHECK(unlink("half.idx") == 0);
    bad_close = false;
    CHECK(unlink("half.dat") == 0);
    CHECK(link("a.idx", "half.idx") == 0);
    CHECK(!isam_file_create(env, "half", schema));
    expect(EEXIST, ISAM_IO_CREATE, ISAM_COMPONENT_IDX, -1);
    CHECK(access("half.dat", F_OK) == -1 && errno == ENOENT);
    CHECK(unlink("half.idx") == 0);
    CHECK(isam_file_create(env, "b", schema));
    CHECK(isam_file_open(a, env, "a") && isam_file_open(b, env, "b"));
    uint64_t id;
    CHECK(isam_record_insert(b, "data", 4, &id) && id == 1);
    struct isam_cursor *cursor = isam_cursor_new();
    CHECK(cursor && isam_cursor_open(cursor, b, ISAM_INDEX_PHYSICAL,
        ISAM_CURSOR_ASCENDING));
    bad_read = b->dat_fd;
    CHECK(!isam_cursor_first(cursor));
    expect(EACCES, ISAM_IO_READ, ISAM_COMPONENT_DAT, ISAM_DAT_PREFIX_LEN);
    bad_read = -1;
    CHECK(isam_cursor_first(cursor) && !isam_last_error());
    CHECK(isam_cursor_close(cursor));
    isam_cursor_free(cursor);

    CHECK(!isam_check("absent"));
    int cause = errno;
    check_workers(a, b);
    CHECK(cause == ENOENT);
    CHECK(isam_last_error() && isam_last_error()->operation == ISAM_IO_OPEN);
    CHECK(isam_last_error()->component == ISAM_COMPONENT_DAT);

    bad_read = a->dat_fd;
    interrupt = short_io = true;
    CHECK(!isam_unique_id(a, &id));
    expect(EACCES, ISAM_IO_READ, ISAM_COMPONENT_DAT, 1);
    zero_io = true;
    CHECK(!isam_unique_id(a, &id));
    expect(EIO, ISAM_IO_READ, ISAM_COMPONENT_DAT, 0);
    bad_read = -1;
    zero_io = false;
    char data[4];
    size_t len;
    CHECK(!isam_record_get(a, 42, data, sizeof data, &len));
    CHECK(errno == ENOENT && !isam_last_error());
    CHECK(!isam_unique_id(a, &id));
    expect(EIO, ISAM_IO_SYNC, ISAM_COMPONENT_DAT, -1);
    bad_close = true;
    CHECK(!isam_file_close(b));
    expect(EBADF, ISAM_IO_CLOSE, ISAM_COMPONENT_IDX, -1);
    bad_close = false;
    CHECK(isam_file_close(a) && !isam_last_error());
    CHECK(isam_env_close(env));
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
