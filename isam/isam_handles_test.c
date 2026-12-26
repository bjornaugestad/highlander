#include "isam_handle_internal.h"
#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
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
    CHECK(isam_file_bind(a, env, "a"));
    CHECK(!isam_file_bind(b, env, "mix") && errno == EBUSY);
    CHECK(!isam_file_bind(b, env, "reverse") && errno == EBUSY);
    CHECK(isam_file_bind(b, env, "b"));
    CHECK(isam_file_unbind(a));
    CHECK(!isam_file_bind(a, env, "mix") && errno == EBUSY);
    CHECK(isam_file_unbind(b));

    /* A mismatch is detectable only while a component is claimed. */
    CHECK(isam_file_bind(b, env, "mix"));
    CHECK(isam_file_unbind(b));
    CHECK(isam_file_bind(a, env, "alias"));
    CHECK(isam_file_bind(b, env, "a"));
    const struct isam_schema *schema = isam_file_get_schema(a);
    CHECK(isam_cursor_bind(cursor, a, ISAM_INDEX_PHYSICAL,
        ISAM_CURSOR_ASCENDING));
    CHECK(!isam_file_unbind(a) && errno == EBUSY);
    CHECK(isam_file_unbind(b));
    CHECK(isam_schema_get_min_len(schema) == 4);
    CHECK(!isam_cursor_first(cursor) && errno == ENOENT);
    CHECK(isam_cursor_unbind(cursor));
    CHECK(isam_file_unbind(a));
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
        CHECK(isam_file_bind(p->file, p->env, p->name));
        meet(p->gate);
        meet(p->gate);
        CHECK(isam_file_unbind(p->file));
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
    CHECK(a && b && isam_file_bind(a, env, "a"));
    fail_close = true;
    fail_read = true;
    CHECK(!isam_file_bind(b, env, "alias") && errno == EACCES);
    CHECK(!fail_close && !fail_read && b->shared == NULL);
    CHECK(a->shared->references == 1);
    CHECK(isam_file_bind(b, env, "alias"));
    fail_close = true;
    CHECK(!isam_file_unbind(a) && errno == ENOSPC);
    CHECK(!fail_close && a->shared == NULL && b->shared->references == 1);
    CHECK(!isam_file_bind(a, env, "mix") && errno == EBUSY);
    fail_close = true;
    CHECK(!isam_file_unbind(b) && errno == ENOSPC);
    CHECK(isam_file_bind(a, env, "mix") && isam_file_unbind(a));
    CHECK(!isam_file_bind(b, env, "same") && errno == EIO);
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
    CHECK(isam_file_bind(p->file, p->env, p->name));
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
    CHECK(pending.file && file && isam_file_bind(file, env, "a"));
    struct isam_shared_file *shared = file->shared;
    THREAD(pthread_barrier_init(&gate, NULL, 2));
    THREAD(pthread_create(&thread, NULL, pending_open, &pending));
    meet(&gate);
    /* Metadata validation holds the pair latch, never the registry. */
    CHECK(pthread_rwlock_trywrlock(&shared->latch) == EBUSY);
    CHECK(isam_file_unbind(file));
    CHECK(!isam_file_bind(file, env, "mix") && errno == EBUSY);
    CHECK(isam_file_bind(file, env, "b"));
    CHECK(file->shared != shared);
    CHECK(isam_file_unbind(file));
    meet(&gate);
    THREAD(pthread_join(thread, NULL));
    CHECK(pending.file->shared == shared && shared->references == 1);
    CHECK(isam_file_unbind(pending.file));
    THREAD(pthread_barrier_destroy(&gate));
    isam_file_free(pending.file);
    isam_file_free(file);
}

struct contender {
    pthread_barrier_t *gate;
    bool reader;
    bool opened;
};

static void *compete(void *arg)
{
    struct contender *p = arg;
    assert(p != NULL && p->gate != NULL);

    struct isam_env *env = isam_env_new();
    CHECK(env);
    meet(p->gate);
    status_t result = p->reader ? isam_env_bind_readonly(env, "root")
                                : isam_env_bind(env, ".");
    CHECK(result || errno == EBUSY);
    p->opened = result == success;
    meet(p->gate);
    if (result)
        CHECK(isam_env_unbind(env));

    isam_env_free(env);
    return NULL;
}

static void check_contenders(void)
{
    pthread_barrier_t gate;
    THREAD(pthread_barrier_init(&gate, NULL, 2));
    for (size_t i = 0; i < 4; i++) {
        struct contender a = { &gate, (i & 1) != 0, false };
        struct contender b = { &gate, (i & 2) != 0, false };
        pthread_t t;
        THREAD(pthread_create(&t, NULL, compete, &a));
        compete(&b);
        THREAD(pthread_join(t, NULL));
        if (a.reader && b.reader)
            CHECK(a.opened && b.opened);
        else
            CHECK(a.opened != b.opened);
    }

    THREAD(pthread_barrier_destroy(&gate));
}

static void check_child(const char *program, const char *mode)
{
    assert(program != NULL && mode != NULL);

    pid_t pid = fork();
    CHECK(pid >= 0);
    if (pid == 0) {
        execl(program, program, mode, (char *)NULL);
        _exit(127);
    }

    int status;
    CHECK(waitpid(pid, &status, 0) == pid);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static int probe(const char *mode)
{
    assert(mode != NULL);

    struct isam_env *env = isam_env_new();
    CHECK(env);
    CHECK(!isam_env_bind(env, ".") && errno == EBUSY);
    if (strcmp(mode, "shared") == 0) {
        CHECK(isam_env_bind_readonly(env, "root"));
        CHECK(isam_env_unbind(env));
    } else {
        CHECK(!isam_env_bind_readonly(env, "root") && errno == EBUSY);
    }

    isam_env_free(env);
    return 0;
}

static void check_readers(const char *program, struct isam_schema *schema)
{
    assert(program != NULL && schema != NULL);

    struct isam_env *a = isam_env_new();
    struct isam_env *b = isam_env_new();
    struct isam_env *c = isam_env_new();
    struct isam_file *file = isam_file_new();
    struct isam_file *other = isam_file_new();
    struct isam_cursor *cursor = isam_cursor_new();
    CHECK(a && b && c && file && other && cursor);

    CHECK(isam_env_bind(a, ".") && !isam_env_is_readonly(a));
    CHECK(!isam_env_bind_readonly(b, "root") && errno == EBUSY);
    check_child(program, "exclusive");
    CHECK(isam_file_bind(file, a, "a"));
    uint64_t id;
    CHECK(isam_record_insert(file, "test", 4, &id) && id == 1);
    CHECK(isam_file_unbind(file) && isam_env_unbind(a));

    CHECK(isam_env_bind_readonly(a, ".") && isam_env_is_readonly(a));
    CHECK(isam_env_bind_readonly(b, "root") && isam_env_is_readonly(b));
    CHECK(!isam_env_bind(c, "./.") && errno == EBUSY);
    check_child(program, "shared");
    CHECK(chdir("..") == 0);
    CHECK(isam_file_bind(file, a, "a") && isam_file_bind(other, b, "alias"));
    CHECK(chdir(directory) == 0);
    CHECK((fcntl(file->dat_fd, F_GETFL) & O_ACCMODE) == O_RDONLY);
    CHECK((fcntl(file->idx_fd, F_GETFL) & O_ACCMODE) == O_RDONLY);
    CHECK(!isam_file_create(a, "new", schema) && errno == EROFS);
    CHECK(access("new.dat", F_OK) == -1 && errno == ENOENT);
    id = 77;
    CHECK(!isam_record_insert(file, "fail", 4, &id) && errno == EROFS);
    CHECK(id == 77);
    CHECK(!isam_record_update(file, 1, "fail", 4) && errno == EROFS);
    CHECK(!isam_record_delete(file, 1) && errno == EROFS);
    CHECK(!isam_unique_id(file, &id) && errno == EROFS && id == 77);
    CHECK(!isam_set_unique(file, 42) && errno == EROFS);
    CHECK(isam_file_unbind(file) && isam_env_unbind(a));
    CHECK(!isam_env_bind(c, ".") && errno == EBUSY);

    char buf[4];
    size_t len;
    CHECK(isam_record_get(other, 1, buf, sizeof buf, &len));
    CHECK(len == 4 && memcmp(buf, "test", 4) == 0);
    CHECK(isam_cursor_bind(cursor, other, ISAM_INDEX_PHYSICAL,
        ISAM_CURSOR_ASCENDING));
    CHECK(isam_cursor_first(cursor));
    CHECK(isam_cursor_get(cursor, &id, buf, sizeof buf, &len));
    CHECK(id == 1 && len == 4 && memcmp(buf, "test", 4) == 0);
    CHECK(isam_cursor_unbind(cursor));
    CHECK(isam_file_unbind(other) && isam_env_unbind(b));
    CHECK(isam_env_bind(b, ".") && !isam_env_is_readonly(b));
    CHECK(isam_file_bind(file, b, "a"));
    CHECK(isam_unique_id(file, &id) && id == 1);
    CHECK(isam_file_unbind(file) && isam_env_unbind(b));
    isam_cursor_free(cursor);
    isam_file_free(other);
    isam_file_free(file);
    isam_env_free(c);
    isam_env_free(b);
    isam_env_free(a);
}

/* Kill an idle owner with both directory and component locks held. */
static void check_owner_death(void)
{
    int ready[2];
    CHECK(pipe(ready) == 0);
    pid_t pid = fork();
    CHECK(pid >= 0);
    if (pid == 0) {
        alarm(30);
        CHECK(close(ready[0]) == 0);
        struct isam_env *owner = isam_env_new();
        struct isam_file *held = isam_file_new();
        CHECK(owner && held && isam_env_bind(owner, "."));
        CHECK(isam_file_bind(held, owner, "a"));
        CHECK(write(ready[1], "!", 1) == 1);
        pause();
        _exit(1);
    }

    char byte;
    CHECK(close(ready[1]) == 0 && read(ready[0], &byte, 1) == 1);
    CHECK(close(ready[0]) == 0);
    struct isam_env *env = isam_env_new();
    struct isam_file *file = isam_file_new();
    CHECK(env && file);
    CHECK(!isam_env_bind_readonly(env, ".") && errno == EBUSY);
    CHECK(kill(pid, SIGKILL) == 0);
    int status;
    CHECK(waitpid(pid, &status, 0) == pid);
    CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL);
    CHECK(isam_env_bind(env, ".") && isam_file_bind(file, env, "a"));
    CHECK(isam_file_unbind(file) && isam_env_unbind(env));
    isam_file_free(file);
    isam_env_free(env);
}

static void check_migration(void)
{
    struct isam_env *src = isam_env_new();
    struct isam_env *dst = isam_env_new();
    struct isam_file *old = isam_file_new();
    struct isam_file *new_file = isam_file_new();
    struct isam_schema *schema = isam_schema_new(5, 5);
    CHECK(src && dst && old && new_file && schema);
    CHECK(mkdir("source", 0700) == 0);
    CHECK(link("a.dat", "source/a.dat") == 0);
    CHECK(link("a.idx", "source/a.idx") == 0);
    CHECK(mkdir("copy", 0700) == 0);
    CHECK(chmod("a.dat", 0400) == 0 && chmod("a.idx", 0400) == 0);
    CHECK(chmod("source", 0500) == 0);
    CHECK(isam_env_bind_readonly(src, "source") && isam_env_bind(dst, "copy"));
    CHECK(isam_file_bind(old, src, "a"));
    CHECK(isam_file_create(dst, "a", schema));
    CHECK(isam_file_bind(new_file, dst, "a"));
    char record[5] = {0};
    size_t len;
    uint64_t id;
    CHECK(isam_record_get(old, 1, record, sizeof record, &len) && len == 4);
    record[4] = '!';
    CHECK(isam_record_insert(new_file, record, sizeof record, &id));
    CHECK(isam_file_unbind(new_file) && isam_env_unbind(dst));
    CHECK(isam_record_get(old, 1, record, sizeof record, &len));
    CHECK(len == 4 && memcmp(record, "test", 4) == 0);
    CHECK(isam_file_unbind(old) && isam_env_unbind(src));
    CHECK(isam_env_bind_readonly(dst, "copy"));
    CHECK(isam_file_bind(new_file, dst, "a"));
    memset(record, 0, sizeof record);
    CHECK(isam_record_get(new_file, id, record, sizeof record, &len));
    CHECK(len == 5 && memcmp(record, "test!", 5) == 0);
    CHECK(isam_file_unbind(new_file) && isam_env_unbind(dst));
    isam_schema_free(schema);
    isam_file_free(new_file);
    isam_file_free(old);
    isam_env_free(dst);
    isam_env_free(src);
    CHECK(chmod("source", 0700) == 0);
    CHECK(unlink("copy/a.dat") == 0 && unlink("copy/a.idx") == 0);
    CHECK(rmdir("copy") == 0);
    CHECK(unlink("source/a.dat") == 0 && unlink("source/a.idx") == 0);
    CHECK(rmdir("source") == 0);
}

static void check_overlap(void)
{
    CHECK(mkdir("other", 0700) == 0);
    CHECK(link("a.dat", "other/x.dat") == 0);
    CHECK(symlink("../a.idx", "other/x.idx") == 0);
    CHECK(link("b.dat", "other/y.dat") == 0);
    CHECK(link("a.idx", "other/y.idx") == 0);

    struct isam_env *a = isam_env_new();
    struct isam_env *b = isam_env_new();
    struct isam_file *first = isam_file_new();
    struct isam_file *last = isam_file_new();
    struct isam_file *foreign = isam_file_new();
    CHECK(a && b && first && last && foreign);
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.read_at = read_at;
    isam_env_set_io_ops(b, &ops);
    CHECK(isam_env_bind(a, ".") && isam_env_bind_readonly(b, "other"));
    CHECK(isam_file_bind(first, a, "a") && isam_file_bind(last, a, "alias"));
    CHECK(isam_file_unbind(first));
    fail_read = true;
    CHECK(!isam_file_bind(foreign, b, "x") && errno == EBUSY);
    CHECK(!isam_file_bind(foreign, b, "y") && errno == EBUSY);
    CHECK(fail_read);
    fail_read = false;
    CHECK(isam_file_bind(first, a, "b") && isam_file_unbind(first));
    CHECK(isam_file_unbind(last));
    CHECK(isam_file_bind(foreign, b, "x"));
    CHECK(!isam_file_bind(first, a, "other/x") && errno == EBUSY);
    CHECK(isam_file_unbind(foreign));
    CHECK(isam_env_unbind(b) && isam_env_bind(b, "other"));
    CHECK(isam_file_bind(foreign, b, "x"));
    CHECK(!isam_file_bind(first, a, "a") && errno == EBUSY);
    CHECK(isam_file_unbind(foreign) && isam_env_unbind(b));
    CHECK(isam_file_bind(first, a, "a") && isam_file_unbind(first));
    CHECK(isam_env_unbind(a));
    isam_file_free(first);
    isam_file_free(last);
    isam_file_free(foreign);
    isam_env_free(a);
    isam_env_free(b);
    CHECK(unlink("other/x.dat") == 0 && unlink("other/x.idx") == 0);
    CHECK(unlink("other/y.dat") == 0 && unlink("other/y.idx") == 0);
    CHECK(rmdir("other") == 0);
}

int main(int argc, char **argv)
{
    alarm(60);
    if (argc == 2)
        return probe(argv[1]);

    char *program = realpath(argv[0], NULL);
    CHECK(program != NULL);
    CHECK(mkdtemp(directory) != NULL && chdir(directory) == 0);
    struct isam_env *env = isam_env_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    CHECK(env && schema);
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.read_at = read_at;
    ops.close = close_fd;
    isam_env_set_io_ops(env, &ops);
    CHECK(isam_env_bind(env, "."));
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
    CHECK(isam_env_unbind(env));
    isam_env_free(env);
    CHECK(symlink(".", "root") == 0);
    check_contenders();
    check_readers(program, schema);
    check_overlap();
    check_owner_death();
    check_migration();
    CHECK(unlink("root") == 0);
    free(program);
    puts("ISAM shared readers, exclusive writer and component ownership: OK");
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
