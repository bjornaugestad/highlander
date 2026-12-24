#include "isam_check_internal.h"
#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include "isam_idx.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef CHECK_ISAM

static char directory[] = "./isam-mt-XXXXXX";

static void report(int line, const char *expr, int cause)
{
    fprintf(stderr, "isam_mt_test:%d: %s: %s (fixture %s)\n",
        line, expr, strerror(cause), directory);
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

enum operation { ISSUE, INSERT_SLOT, DELETE_SLOT, APPEND, REPLACE, READ_SLOT,
    PUSH_PAGE, POP_PAGE };
enum { PER_PAGE = 510, SLOTS = 3 * PER_PAGE + 1 };

struct worker {
    struct isam_file *file;
    enum operation op;
    bool partial;
    bool reader;
    pthread_barrier_t gate;
    uint64_t target;
    uint64_t result;
    char payload;
    uint64_t other_id;
};

/* Only A pauses inside I/O. B uses the same backend. */
static _Thread_local struct worker *armed;

static void meet(struct worker *p)
{
    assert(p != NULL);

    int rc = pthread_barrier_wait(&p->gate);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

/* B reaches the real latch while A is paused inside write_at.
 * Release A only after proving contention on the correct pair. */
static _Thread_local struct worker *waiting;
static _Thread_local bool reject;

static void contend(pthread_rwlock_t *lock, bool reader)
{
    assert(lock != NULL);

    if (waiting == NULL)
        return;

    CHECK(lock == &waiting->file->shared->latch);
    CHECK(reader == waiting->reader);
    int rc = reader ? pthread_rwlock_tryrdlock(lock) : pthread_rwlock_trywrlock(lock);
    CHECK(rc == EBUSY);
    meet(waiting);
    waiting = NULL;
}

int __real_pthread_rwlock_rdlock(pthread_rwlock_t *lock);
int __real_pthread_rwlock_wrlock(pthread_rwlock_t *lock);
int __wrap_pthread_rwlock_rdlock(pthread_rwlock_t *lock);
int __wrap_pthread_rwlock_wrlock(pthread_rwlock_t *lock);

int __wrap_pthread_rwlock_rdlock(pthread_rwlock_t *lock)
{
    contend(lock, true);
    if (reject)
        return EAGAIN;

    return __real_pthread_rwlock_rdlock(lock);
}

int __wrap_pthread_rwlock_wrlock(pthread_rwlock_t *lock)
{
    contend(lock, false);
    if (reject)
        return EAGAIN;

    return __real_pthread_rwlock_wrlock(lock);
}

static status_t read_at(void *context, int fd, off_t offset,
    void *dest, size_t len, size_t *received)
{
    assert(context == NULL && fd >= 0 && offset >= 0);
    assert(dest != NULL && len > 0 && received != NULL);

    if (armed != NULL && armed->op == READ_SLOT) {
        struct worker *p = armed;
        armed = NULL;
        meet(p);
        meet(p);
    }

    return isam_io_posix_ops()->read_at(context, fd, offset, dest, len, received);
}

/* A recycled allocation may update the free-page head first.
 * Pause only at publication of the new record head. On pop,
 * observe detachment before pausing at the first release write. */
static bool stack_pause(struct worker *p, int fd, off_t offset,
    const void *src, size_t len)
{
    assert(p != NULL && p->file != NULL && p->target > 0);
    assert(p->op == PUSH_PAGE || p->op == POP_PAGE);
    assert(fd >= 0 && offset >= 0 && src != NULL && len > 0);

    if (fd != p->file->idx_fd)
        return false;

    uint64_t page = 1 + (p->target - 1) / PER_PAGE;
    CHECK(len == ISAM_IDX_PAGE_SIZE);
    if (offset != 0) {
        if (p->op == PUSH_PAGE)
            return false;

        CHECK(p->partial && (uint64_t)offset == page * ISAM_IDX_PAGE_SIZE);
        return true;
    }

    struct isam_idx_header header;
    CHECK(isam_idx_header_decode(src, len, &header));
    if (p->op == POP_PAGE) {
        CHECK(header.free_record_head == page - 1);
        p->partial = true;
        return false;
    }

    p->partial = header.free_record_head == page;
    return p->partial;
}

static status_t write_at(void *context, int fd, off_t offset,
    const void *src, size_t len, size_t *written)
{
    assert(context == NULL && fd >= 0 && offset >= 0);
    assert(src != NULL && len > 0 && written != NULL);

    if (armed != NULL) {
        struct worker *p = armed;
        if ((p->op == PUSH_PAGE || p->op == POP_PAGE) &&
            !stack_pause(p, fd, offset, src, len))
            return isam_io_posix_ops()->write_at(context, fd, offset, src, len, written);

        if (p->op == APPEND && !p->partial) {
            CHECK(len == 1);
            p->partial = true;
            return isam_io_posix_ops()->write_at(context, fd, offset, src, len, written);
        }

        if (p->op == REPLACE && !p->partial) {
            CHECK(len == 8);
            p->partial = true;
            return isam_io_posix_ops()->write_at(context, fd, offset, src, 3, written);
        }

        if (p->op == REPLACE)
            CHECK(len == 5);

        armed = NULL;
        meet(p);
        meet(p);
    }

    return isam_io_posix_ops()->write_at(context, fd, offset, src, len, written);
}

static void *run(void *arg)
{
    struct worker *p = arg;

    assert(p != NULL && p->file != NULL);
    assert(armed == NULL);

    armed = p;
    switch (p->op) {
    case READ_SLOT: {
        char value;
        size_t len;
        CHECK(isam_record_get(p->file, 1, &value, 1, &len));
        CHECK(len == 1 && value == 'A');
        break;
    }
    case ISSUE:
        CHECK(isam_unique_id(p->file, &p->result));
        break;
    case APPEND:
    case POP_PAGE:
    case INSERT_SLOT:
        CHECK(isam_record_insert(p->file, &p->payload, 1, &p->result));
        break;
    case REPLACE:
        CHECK(isam_record_update(p->file, 1, "newbytes", 8));
        break;
    case PUSH_PAGE:
        CHECK(isam_record_delete(p->file, p->target));
        break;
    case DELETE_SLOT:
        CHECK(isam_record_delete(p->file, 1));
        break;
    }

    CHECK(armed == NULL);
    return NULL;
}

enum request { NEXT_ID, INSERT_BYTE, DELETE_AGAIN, RAISE_FLOOR, EXHAUSTED,
    OPEN, FETCH, SCAN, DELETE_TARGET };

static void compete(struct worker *p, struct isam_file *b,
    struct isam_file *other, enum request request,
    uint64_t *result)
{
    assert(p != NULL && p->file != NULL && b != NULL && other != NULL);
    assert(result != NULL);
    assert(waiting == NULL);

    p->partial = false;
    p->reader = request == OPEN || request == FETCH || request == SCAN;

    pthread_t thread;
    THREAD(pthread_create(&thread, NULL, run, p));
    meet(p);

    uint64_t id;
    CHECK(isam_unique_id(other, &id));
    p->other_id++;
    CHECK(id == p->other_id);

    char data[8];
    size_t len;
    waiting = p;
    switch (request) {
    case OPEN:
        CHECK(isam_file_open(b, p->file->env, "data"));
        break;
    case FETCH:
        CHECK(isam_record_get(b, 1, data, sizeof data, &len));
        CHECK(len == sizeof data && memcmp(data, "newbytes", len) == 0);
        break;
    case SCAN: {
        struct isam_cursor *cursor = isam_cursor_new();
        CHECK(cursor != NULL);
        CHECK(isam_cursor_open(cursor, b, ISAM_INDEX_PHYSICAL, ISAM_CURSOR_ASCENDING));
        CHECK(isam_cursor_first(cursor));
        CHECK(waiting == NULL);
        CHECK(isam_cursor_get(cursor, result, data, sizeof data, &len));
        CHECK(*result == 1 && len == sizeof data && memcmp(data, "newbytes", len) == 0);
        CHECK(isam_cursor_close(cursor));
        isam_cursor_free(cursor);
        break;
    }
    case NEXT_ID:
        CHECK(isam_unique_id(b, result));
        break;
    case INSERT_BYTE:
        CHECK(isam_record_insert(b, "B", 1, result));
        break;
    case DELETE_TARGET:
        CHECK(isam_record_delete(b, p->target));
        break;
    case DELETE_AGAIN:
        CHECK(!isam_record_delete(b, 1) && errno == ENOENT);
        break;
    case RAISE_FLOOR:
        CHECK(isam_set_unique(b, 100));
        break;
    case EXHAUSTED:
        *result = 42;
        CHECK(!isam_unique_id(b, result) && errno == EOVERFLOW);
        CHECK(*result == 42);
        break;
    }

    CHECK(waiting == NULL);
    THREAD(pthread_join(thread, NULL));
}

static void check_byte(struct isam_file *p, uint64_t id, char expected)
{
    assert(p != NULL && id > 0);

    char value;
    size_t len;
    CHECK(isam_record_get(p, id, &value, 1, &len));
    CHECK(len == 1 && value == expected);
}

static void check_pair(const char *name)
{
    assert(name != NULL && *name != '\0');

    char path[128];
    int n = snprintf(path, sizeof path, "%s/%s", directory, name);
    CHECK(n > 0 && (size_t)n + sizeof ".dat" <= sizeof path);
    struct isam_check_error error;
    CHECK(isam_check_pair(isam_io_posix_ops(), path, &error));
    strcpy(path + n, ".dat");
    CHECK(unlink(path) == 0);
    strcpy(path + n, ".idx");
    CHECK(unlink(path) == 0);
}

static void reopen_stack(struct isam_file *a, struct isam_file *b, bool full)
{
    assert(a != NULL && b != NULL && a->env == b->env);

    struct isam_env *env = a->env;
    CHECK(isam_file_close(a));
    CHECK(isam_file_close(b));
    char path[sizeof directory + sizeof "/stack"];
    snprintf(path, sizeof path, "%s/stack", directory);
    struct isam_check_error error;
    CHECK(isam_check_pair(isam_io_posix_ops(), path, &error));
    CHECK(isam_file_open(a, env, "stack"));
    CHECK(isam_file_open(b, env, "stack"));

    struct isam_idx_header header;
    uint64_t pages;
    CHECK(isam_idx_read_metadata(isam_io_posix_ops(), b->idx_fd, &header, &pages));
    CHECK(pages == 5);
    CHECK(header.free_record_head == (full ? 4 : 0));
    CHECK(header.free_page_head == (full ? 0 : 4));
}

/* IDX-RECORD-1 holds 510 IDs. Cross three full pages and leave
 * exactly one ID on the fourth. Use real CRUD for every transition. */
static void check_stack(struct worker *a, struct isam_file *b,
    struct isam_file *other, const struct isam_schema *schema)
{
    assert(a != NULL && a->file != NULL && b != NULL);
    assert(other != NULL && schema != NULL);

    struct isam_env *env = other->env;
    CHECK(isam_file_create(env, "stack", schema));
    CHECK(isam_file_open(a->file, env, "stack"));
    CHECK(isam_file_open(b, env, "stack"));
    uint64_t slot;
    for (uint64_t id = 1; id <= SLOTS; id++) {
        CHECK(isam_record_insert(b, "x", 1, &slot));
        CHECK(slot == id);
    }

    for (size_t round = 0; round < 2; round++) {
        a->op = PUSH_PAGE;
        for (uint64_t id = 1; id <= SLOTS; id++) {
            if ((id - 1) % PER_PAGE == 0) {
                /* B must reuse the ID A is about to publish. */
                a->target = id;
                compete(a, b, other, INSERT_BYTE, &slot);
                CHECK(a->partial && slot == id);
                check_byte(b, id, 'B');
            }

            CHECK(isam_record_delete(b, id));
        }

        reopen_stack(a->file, b, true);
        a->op = POP_PAGE;
        for (uint64_t id = SLOTS; id > 0; id--) {
            if ((id - 1) % PER_PAGE == 0) {
                /* B deletes A's new occupant, forcing the detached
                 * page straight back onto the record stack. */
                a->target = id;
                compete(a, b, other, DELETE_TARGET, &slot);
                CHECK(a->partial && a->result == id);
            }

            CHECK(isam_record_insert(b, "R", 1, &slot));
            CHECK(slot == id);
        }

        reopen_stack(a->file, b, false);
        for (uint64_t id = 1; id <= SLOTS; id++)
            check_byte(b, id, 'R');
    }

    CHECK(isam_record_insert(b, "z", 1, &slot));
    CHECK(slot == SLOTS + 1);
    CHECK(isam_file_close(a->file));
    CHECK(isam_file_close(b));
    check_pair("stack");
    puts("ISAM competing stack page publication, release and reuse: OK");
}

int main(void)
{
    alarm(60);
    CHECK(mkdtemp(directory) != NULL);
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.read_at = read_at;
    ops.write_at = write_at;
    struct isam_env *env = isam_env_new();
    struct isam_schema *schema = isam_schema_new(1, 1);
    struct worker a = { .file = isam_file_new(), .payload = 'A' };
    struct isam_file *b = isam_file_new();
    struct isam_file *other = isam_file_new();
    CHECK(env && schema && a.file && b && other);
    THREAD(pthread_barrier_init(&a.gate, NULL, 2));
    isam_env_set_io_ops(env, &ops);
    CHECK(isam_env_open(env, directory));
    CHECK(isam_file_create(env, "data", schema));
    CHECK(isam_file_create(env, "other", schema));
    CHECK(isam_file_open(a.file, env, "data"));
    CHECK(isam_file_open(b, env, "data"));
    CHECK(isam_file_open(other, env, "other"));

    uint64_t second, slot;
    a.op = ISSUE;
    compete(&a, b, other, NEXT_ID, &second);
    uint64_t first = a.result;
    a.op = INSERT_SLOT;
    compete(&a, b, other, INSERT_BYTE, &slot);
    CHECK(first == 1 && second == 2 && a.result == 1 && slot == 2);

    CHECK(isam_file_close(a.file));
    CHECK(isam_file_close(b));

    CHECK(isam_file_open(a.file, env, "data"));
    CHECK(isam_file_open(b, env, "data"));
    check_byte(b, a.result, 'A');
    check_byte(b, slot, 'B');
    CHECK(isam_unique_id(b, &second) && second == 3);

    a.op = READ_SLOT;
    pthread_t reader;
    THREAD(pthread_create(&reader, NULL, run, &a));
    meet(&a);
    CHECK(pthread_rwlock_trywrlock(&b->shared->latch) == EBUSY);
    check_byte(b, 1, 'A');
    meet(&a);
    THREAD(pthread_join(reader, NULL));

    reject = true;
    char value;
    size_t len = 42;
    CHECK(!isam_record_get(b, 1, &value, 1, &len) && errno == EAGAIN);
    CHECK(len == 42);
    CHECK(!isam_record_delete(b, 1) && errno == EAGAIN);
    reject = false;

    a.op = DELETE_SLOT;
    compete(&a, b, other, DELETE_AGAIN, &second);
    a.op = INSERT_SLOT;
    a.payload = 'C';
    compete(&a, b, other, INSERT_BYTE, &slot);
    CHECK(a.result == 1 && slot == 3);
    check_byte(b, 1, 'C');
    check_byte(b, 2, 'B');
    check_byte(b, 3, 'B');

    a.op = ISSUE;
    compete(&a, b, other, RAISE_FLOOR, &second);
    CHECK(a.result == 4);
    CHECK(isam_unique_id(b, &second) && second == 100);
    CHECK(isam_set_unique(b, UINT64_MAX));
    compete(&a, b, other, EXHAUSTED, &second);
    CHECK(a.result == UINT64_MAX);

    CHECK(isam_file_close(b));
    a.op = APPEND;
    compete(&a, b, other, OPEN, &slot);
    CHECK(a.partial && a.result == 4);
    check_byte(b, 4, 'C');
    CHECK(isam_file_close(b));
    CHECK(isam_file_close(a.file));

    check_stack(&a, b, other, schema);
    isam_schema_free(schema);
    schema = isam_schema_new(8, 8);
    CHECK(schema && isam_file_create(env, "wide", schema));
    CHECK(isam_file_open(a.file, env, "wide"));
    CHECK(isam_file_open(b, env, "wide"));
    CHECK(isam_record_insert(b, "oldbytes", 8, &slot) && slot == 1);
    a.op = REPLACE;
    compete(&a, b, other, FETCH, &slot);
    CHECK(isam_record_update(b, 1, "oldbytes", 8));
    compete(&a, b, other, SCAN, &slot);
    CHECK(isam_file_close(a.file));
    CHECK(isam_file_close(b));
    check_pair("wide");

    CHECK(isam_file_close(other));
    CHECK(isam_env_close(env));
    isam_file_free(other);
    isam_file_free(b);
    isam_file_free(a.file);
    isam_schema_free(schema);
    isam_env_free(env);
    THREAD(pthread_barrier_destroy(&a.gate));
    check_pair("data");
    check_pair("other");
    CHECK(rmdir(directory) == 0);
    alarm(0);

    puts("ISAM worker handles, IDs, slot reuse, partial append and short writes: OK");
    return EXIT_SUCCESS;
}
#endif
