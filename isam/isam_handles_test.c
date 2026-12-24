#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#ifdef CHECK_ISAM

static char directory[] = "./isam-handles-XXXXXX";

static void report(int line, const char *expr, int cause)
{
    assert(expr != NULL);

    fprintf(stderr, "isam_handles_test:%d error=%d: %s (%s)\n",
        line, cause, expr, directory);
    exit(EXIT_FAILURE);
}

#define CHECK(expr) do { \
    if (!(expr)) \
        report(__LINE__, #expr, errno); \
} while (0)

#define THREAD(expr) do { \
    int rc = (expr); \
    if (rc != 0) \
        report(__LINE__, #expr, rc); \
} while (0)

static void check_aliases(struct isam_env *env)
{
    assert(env != NULL);

    struct isam_file *a = isam_file_new();
    struct isam_file *b = isam_file_new();
    struct isam_cursor *cursor = isam_cursor_new();
    CHECK(a && b && cursor);
    CHECK(isam_file_open(a, env, "a"));
    CHECK(!isam_file_open(b, env, "mix") && errno == EBUSY);
    CHECK(!isam_file_open(b, env, "reverse") && errno == EBUSY);
    CHECK(isam_file_open(b, env, "b"));
    CHECK(isam_file_close(a));
    CHECK(!isam_file_open(a, env, "mix") && errno == EBUSY);
    CHECK(isam_file_close(b));

    /* A mismatch is detectable only while a component is claimed. */
    CHECK(isam_file_open(b, env, "mix"));
    CHECK(isam_file_close(b));
    CHECK(isam_file_open(a, env, "alias"));
    CHECK(isam_file_open(b, env, "a"));
    const struct isam_schema *schema = isam_file_get_schema(a);
    CHECK(isam_cursor_open(cursor, a, ISAM_INDEX_PHYSICAL,
        ISAM_CURSOR_ASCENDING));
    CHECK(!isam_file_close(a) && errno == EBUSY);
    CHECK(isam_file_close(b));
    CHECK(isam_schema_get_min_len(schema) == 4);
    CHECK(!isam_cursor_first(cursor) && errno == ENOENT);
    CHECK(isam_cursor_close(cursor));
    CHECK(isam_file_close(a));
    isam_cursor_free(cursor);
    isam_file_free(b);
    isam_file_free(a);
}

static void meet(pthread_barrier_t *p)
{
    assert(p != NULL);

    int rc = pthread_barrier_wait(p);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

struct worker {
    struct isam_env *env;
    struct isam_file *file;
    const char *name;
    pthread_barrier_t *gate;
};

enum { WORKERS = 8, ROUNDS = 16 };

static void *cycle(void *arg)
{
    struct worker *p = arg;
    assert(p != NULL && p->env && p->file && p->name && p->gate);

    for (size_t i = 0; i < ROUNDS; i++) {
        meet(p->gate);
        CHECK(isam_file_open(p->file, p->env, p->name));
        meet(p->gate);
        meet(p->gate);
        CHECK(isam_file_close(p->file));
    }

    return NULL;
}

static void check_workers(struct isam_env *env)
{
    assert(env != NULL);

    pthread_t threads[WORKERS];
    struct worker workers[WORKERS];
    pthread_barrier_t gate;
    THREAD(pthread_barrier_init(&gate, NULL, WORKERS + 1));
    for (size_t i = 0; i < WORKERS; i++) {
        workers[i] = (struct worker){env, isam_file_new(),
            i % 2 ? "alias" : "./a", &gate};
        CHECK(workers[i].file);
        THREAD(pthread_create(&threads[i], NULL, cycle, &workers[i]));
    }

    for (size_t i = 0; i < ROUNDS; i++) {
        meet(&gate);
        meet(&gate);
        struct isam_shared_file *shared = workers[0].file->shared;
        CHECK(shared != NULL && shared->references == WORKERS);
        for (size_t j = 1; j < WORKERS; j++)
            CHECK(workers[j].file->shared == shared);

        meet(&gate);
    }

    for (size_t i = 0; i < WORKERS; i++) {
        THREAD(pthread_join(threads[i], NULL));
        isam_file_free(workers[i].file);
    }

    THREAD(pthread_barrier_destroy(&gate));
}

/* Inject errors only in this thread. Close still consumes its fd. */
static _Thread_local bool fail_close;
static _Thread_local bool fail_read;

static status_t close_fd(void *context, int fd)
{
    assert(context == NULL && fd >= 0);

    if (!isam_io_posix_ops()->close(context, fd))
        return failure;

    if (fail_close) {
        fail_close = false;
        return fail(ENOSPC);
    }

    return success;
}

static void check_failures(struct isam_env *env)
{
    assert(env != NULL);

    struct isam_file *a = isam_file_new();
    struct isam_file *b = isam_file_new();
    CHECK(a && b && isam_file_open(a, env, "a"));
    fail_close = true;
    fail_read = true;
    CHECK(!isam_file_open(b, env, "alias") && errno == EACCES);
    CHECK(!fail_close && !fail_read && b->shared == NULL);
    CHECK(a->shared->references == 1);
    CHECK(isam_file_open(b, env, "alias"));
    fail_close = true;
    CHECK(!isam_file_close(a) && errno == ENOSPC);
    CHECK(!fail_close && a->shared == NULL && b->shared->references == 1);
    CHECK(!isam_file_open(a, env, "mix") && errno == EBUSY);
    fail_close = true;
    CHECK(!isam_file_close(b) && errno == ENOSPC);
    CHECK(isam_file_open(a, env, "mix") && isam_file_close(a));
    CHECK(!isam_file_open(b, env, "same") && errno == EIO);
    isam_file_free(b);
    isam_file_free(a);
}

static _Thread_local pthread_barrier_t *pause_read;

static status_t read_at(void *context, int fd, off_t offset,
    void *dest, size_t len, size_t *count)
{
    assert(context == NULL && fd >= 0 && offset >= 0);
    assert(dest != NULL && len > 0 && count != NULL);

    if (fail_read) {
        fail_read = false;
        return fail(EACCES);
    }

    if (pause_read != NULL) {
        meet(pause_read);
        meet(pause_read);
        pause_read = NULL;
    }

    return isam_io_posix_ops()->read_at(context, fd, offset, dest, len, count);
}

static void *pending_open(void *arg)
{
    struct worker *p = arg;
    assert(p != NULL && p->env && p->file && p->name && p->gate);

    pause_read = p->gate;
    CHECK(isam_file_open(p->file, p->env, p->name));
    CHECK(pause_read == NULL);
    return NULL;
}

static void check_pending(struct isam_env *env)
{
    assert(env != NULL);

    pthread_barrier_t gate;
    pthread_t thread;
    struct worker pending = {env, isam_file_new(), "alias", &gate};
    struct isam_file *file = isam_file_new();
    CHECK(pending.file && file && isam_file_open(file, env, "a"));
    struct isam_shared_file *shared = file->shared;
    THREAD(pthread_barrier_init(&gate, NULL, 2));
    THREAD(pthread_create(&thread, NULL, pending_open, &pending));
    meet(&gate);
    /* Metadata validation holds the pair latch, never the registry. */
    CHECK(pthread_rwlock_trywrlock(&shared->latch) == EBUSY);
    CHECK(isam_file_close(file));
    CHECK(!isam_file_open(file, env, "mix") && errno == EBUSY);
    CHECK(isam_file_open(file, env, "b"));
    CHECK(file->shared != shared);
    CHECK(isam_file_close(file));
    meet(&gate);
    THREAD(pthread_join(thread, NULL));
    CHECK(pending.file->shared == shared && shared->references == 1);
    CHECK(isam_file_close(pending.file));
    THREAD(pthread_barrier_destroy(&gate));
    isam_file_free(pending.file);
    isam_file_free(file);
}

int main(void)
{
    alarm(60);
    CHECK(mkdtemp(directory) != NULL && chdir(directory) == 0);
    struct isam_env *env = isam_env_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    CHECK(env && schema);
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.read_at = read_at;
    ops.close = close_fd;
    isam_env_set_io_ops(env, &ops);
    CHECK(isam_env_open(env, "."));
    CHECK(isam_file_create(env, "a", schema));
    CHECK(isam_file_create(env, "b", schema));
    CHECK(link("a.dat", "alias.dat") == 0);
    CHECK(symlink("a.idx", "alias.idx") == 0);
    CHECK(link("a.dat", "mix.dat") == 0);
    CHECK(link("b.idx", "mix.idx") == 0);
    CHECK(link("a.idx", "reverse.dat") == 0);
    CHECK(link("a.dat", "reverse.idx") == 0);
    CHECK(link("a.dat", "same.dat") == 0);
    CHECK(link("a.dat", "same.idx") == 0);
    check_failures(env);
    check_aliases(env);
    check_workers(env);
    check_pending(env);
    CHECK(isam_env_close(env));
    isam_env_free(env);
    isam_schema_free(schema);
    const char *paths[] = { "a.dat", "a.idx", "b.dat", "b.idx",
        "mix.dat", "mix.idx", "reverse.dat", "reverse.idx",
        "alias.dat", "alias.idx", "same.dat", "same.idx" };
    for (size_t i = 0; i < sizeof paths / sizeof paths[0]; i++)
        CHECK(unlink(paths[i]) == 0);

    CHECK(chdir("..") == 0 && rmdir(directory) == 0);
    alarm(0);
    puts("ISAM concurrent opens, component aliases and handle lifetime: OK");
    return EXIT_SUCCESS;
}
#endif
