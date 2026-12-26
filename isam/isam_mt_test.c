#include "isam_handle_internal.h"
#include "isam_test_file.h"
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
    PUSH_PAGE, POP_PAGE, FAIL_PEEK, FAIL_UPDATE };
enum { PER_PAGE = 510, SLOTS = 3 * PER_PAGE + 1 };

struct worker {
    struct isam_file *file;
    enum operation op;
    bool partial;
    bool page_top;
    bool short_write;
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

    if (armed != NULL && armed->op == FAIL_PEEK &&
        fd == armed->file->idx_fd && offset == ISAM_RECORD_TOP * ISAM_IDX_PAGE_SIZE) {
        struct worker *p = armed;
        armed = NULL;
        meet(p);
        meet(p);
        errno = EIO;
        return failure;
    }

    if (armed != NULL && armed->op == READ_SLOT) {
        struct worker *p = armed;
        armed = NULL;
        meet(p);
        meet(p);
    }

    return isam_io_posix_ops()->read_at(context, fd, offset, dest, len, received);
}

/* Pause at publication of page 1, or just after promotion when
 * returning the detached page to the free page stack. */
static bool stack_pause(struct worker *p, int fd, off_t offset,
    const void *src, size_t len)
{
    assert(p != NULL && p->file != NULL && p->target > 0);
    assert(p->op == PUSH_PAGE || p->op == POP_PAGE);
    assert(fd >= 0 && offset >= 0 && src != NULL && len > 0);

    if (fd != p->file->idx_fd)
        return false;

    CHECK(len == ISAM_IDX_PAGE_SIZE && offset > 0);
    if (offset == ISAM_IDX_PAGE_SIZE) {
        const unsigned char *top = src;
        CHECK(top[0] == 3);
        p->partial = true;
        return p->op == PUSH_PAGE || p->target == 1 ||
            (p->target - 1) % PER_PAGE != 0;
    }

    if (p->op == PUSH_PAGE)
        return false;

    CHECK(p->partial && offset >= 3 * ISAM_IDX_PAGE_SIZE);
    return true;
}

static status_t write_at(void *context, int fd, off_t offset,
    const void *src, size_t len, size_t *written)
{
    assert(context == NULL && fd >= 0 && offset >= 0);
    assert(src != NULL && len > 0 && written != NULL);

    if (armed != NULL) {
        struct worker *p = armed;
        if (p->page_top) {
            const off_t top = ISAM_PAGE_TOP * ISAM_IDX_PAGE_SIZE;
            if (fd != p->file->idx_fd || offset < top ||
                offset >= top + ISAM_IDX_PAGE_SIZE)
                return isam_io_posix_ops()->write_at(context, fd, offset, src, len, written);

            /* Pause on retry with only the first seven bytes on disk. */
            if (!p->short_write) {
                CHECK(offset == top && len == ISAM_IDX_PAGE_SIZE);
                p->short_write = true;
                return isam_io_posix_ops()->write_at(context, fd, offset, src, 7, written);
            }

            CHECK(offset == top + 7 && len == ISAM_IDX_PAGE_SIZE - 7);
        } else if ((p->op == PUSH_PAGE || p->op == POP_PAGE) &&
            !stack_pause(p, fd, offset, src, len))
            return isam_io_posix_ops()->write_at(context, fd, offset, src, len, written);

        if (p->op == APPEND && !p->partial) {
            CHECK(len == 1);
            p->partial = true;
            return isam_io_posix_ops()->write_at(context, fd, offset, src, len, written);
        }

        if ((p->op == REPLACE || p->op == FAIL_UPDATE) && !p->partial) {
            CHECK(len == 8);
            p->partial = true;
            return isam_io_posix_ops()->write_at(context, fd, offset, src, 3, written);
        }

        if (p->op == REPLACE || p->op == FAIL_UPDATE)
            CHECK(len == 5);

        armed = NULL;
        meet(p);
        meet(p);
        if (p->op == FAIL_UPDATE)
            return fail(ENOSPC);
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
    case FAIL_PEEK:
        p->result = 0;
        CHECK(!isam_record_insert(p->file, "A", &p->result));
        CHECK(errno == EIO && p->result == 0);
        break;
    case READ_SLOT: {
        char value;
        CHECK(isam_record_get(p->file, 1, &value));
        CHECK(value == 'A');
        break;
    }
    case ISSUE:
        CHECK(isam_unique_id(p->file, &p->result));
        break;
    case APPEND:
    case POP_PAGE:
    case INSERT_SLOT:
        CHECK(isam_record_insert(p->file, &p->payload, &p->result));
        break;
    case FAIL_UPDATE:
        CHECK(!isam_record_update(p->file, 1, "newbytes") && errno == ENOSPC);
        CHECK(isam_last_error(p->file->env) != NULL);
        CHECK(isam_last_error(p->file->env)->cause == ENOSPC);
        break;
    case REPLACE:
        CHECK(isam_record_update(p->file, 1, "newbytes"));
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
    OPEN, FETCH, SCAN, DELETE_TARGET, FAILED_GET, FAILED_UPDATE, FAILED_OPEN };

static void compete(struct worker *p, struct isam_file *b,
    struct isam_file *other, enum request request,
    uint64_t *result)
{
    assert(p != NULL && p->file != NULL && b != NULL && other != NULL);
    assert(result != NULL);
    assert(waiting == NULL);

    p->partial = false;
    p->short_write = false;
    p->reader = request == OPEN || request == FETCH || request == SCAN ||
        request == FAILED_GET || request == FAILED_OPEN;

    pthread_t thread;
    THREAD(pthread_create(&thread, NULL, run, p));
    meet(p);

    uint64_t id;
    CHECK(isam_unique_id(other, &id));
    p->other_id++;
    CHECK(id == p->other_id);

    char data[8];
    waiting = p;
    switch (request) {
    case FAILED_GET:
        memset(data, 0, sizeof data);
        CHECK(!isam_record_get(b, 1, data) && errno == EIO);
        CHECK(data[0] == 0);
        break;
    case FAILED_UPDATE:
        CHECK(!isam_record_update(b, 1, "badbytes") && errno == EIO);
        break;
    case FAILED_OPEN:
        CHECK(!isam_file_bind(b, p->file->env, "fault") && errno == EIO);
        break;
    case OPEN:
        CHECK(isam_file_bind(b, p->file->env, "data"));
        break;
    case FETCH:
        CHECK(isam_record_get(b, 1, data));
        CHECK(memcmp(data, "newbytes", sizeof data) == 0);
        break;
    case SCAN: {
        struct isam_cursor *cursor = isam_cursor_new();
        CHECK(cursor != NULL);
        CHECK(isam_cursor_bind(cursor, b, ISAM_INDEX_PHYSICAL));
        CHECK(isam_cursor_read(cursor, data, result, ISAM_FIRST));
        CHECK(waiting == NULL);
        CHECK(*result == 1 && memcmp(data, "newbytes", sizeof data) == 0);
        CHECK(isam_cursor_unbind(cursor));
        isam_cursor_free(cursor);
        break;
    }
    case NEXT_ID:
        CHECK(isam_unique_id(b, result));
        break;
    case INSERT_BYTE:
        CHECK(isam_record_insert(b, "B", result));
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
    CHECK(isam_record_get(p, id, &value));
    CHECK(value == expected);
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
    CHECK(isam_file_unbind(a));
    CHECK(isam_file_unbind(b));
    char path[sizeof directory + sizeof "/stack"];
    snprintf(path, sizeof path, "%s/stack", directory);
    struct isam_check_error error;
    CHECK(isam_check_pair(isam_io_posix_ops(), path, &error));
    CHECK(isam_file_bind(a, env, "stack"));
    CHECK(isam_file_bind(b, env, "stack"));

    struct isam_idx_header header;
    uint64_t pages;
    CHECK(isam_idx_read_metadata(isam_io_posix_ops(), b->idx_fd, &header, &pages));
    CHECK(pages == 6);
    unsigned char buf[16];
    CHECK(isam_io_read_exact(isam_io_posix_ops(), b->idx_fd, 4096, buf, sizeof buf));
    CHECK(buf[0] == 3 && buf[4] == (full ? 1 : 0));
    CHECK(isam_io_read_exact(isam_io_posix_ops(), b->idx_fd, 8192, buf, sizeof buf));
    CHECK(buf[0] == 1 && buf[4] == (full ? 0 : 3));
}

/* IDX-RECORD-2 holds 510 IDs. Cross three full pages and leave
 * exactly one ID on the fourth. Use real CRUD for every transition. */
static void check_stack(struct worker *a, struct isam_file *b,
    struct isam_file *other, const struct isam_schema *schema)
{
    assert(a != NULL && a->file != NULL && b != NULL);
    assert(other != NULL && schema != NULL);

    struct isam_env *env = other->env;
    CHECK(build_and_close(env, "stack", schema));
    CHECK(isam_file_bind(a->file, env, "stack"));
    CHECK(isam_file_bind(b, env, "stack"));
    uint64_t slot;
    for (uint64_t id = 1; id <= SLOTS; id++) {
        CHECK(isam_record_insert(b, "x", &slot));
        CHECK(slot == id);
    }

    for (size_t round = 0; round < 2; round++) {
        a->op = PUSH_PAGE;
        for (uint64_t id = 1; id <= SLOTS; id++) {
            if ((id - 1) % PER_PAGE == 0 || id == 1022) {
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
            if ((id - 1) % PER_PAGE == 0 || id == 1022) {
                /* B deletes A's new occupant, returning any detached
                 * page straight back onto the record stack. */
                a->target = id;
                compete(a, b, other, DELETE_TARGET, &slot);
                CHECK(a->partial && a->result == id);
            }

            CHECK(isam_record_insert(b, "R", &slot));
            CHECK(slot == id);
        }

        reopen_stack(a->file, b, false);
        for (uint64_t id = 1; id <= SLOTS; id++)
            check_byte(b, id, 'R');
    }

    CHECK(isam_record_insert(b, "z", &slot));
    CHECK(slot == SLOTS + 1);
    CHECK(isam_file_unbind(a->file));
    CHECK(isam_file_unbind(b));
    check_pair("stack");
    puts("ISAM competing stack page publication, release and reuse: OK");
}

enum role { UP, DOWN, WRITER, ISSUE_A, ISSUE_B, WORKERS };
enum { ROUNDS = 8, MAX_BYTES = 8193 };

struct participant {
    struct isam_file *file;
    pthread_barrier_t *gate;
    enum role role;
    size_t bytes;
    uint64_t ids[2 * ROUNDS];
};

static void phase(pthread_barrier_t *gate)
{
    assert(gate != NULL);

    int rc = pthread_barrier_wait(gate);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

/* Each occupant of slot 2 has a distinct byte outside the range
 * used for the other slots, even in the one-byte fixture. */
static void put(struct participant *p, uint64_t id, int value)
{
    assert(p != NULL && p->file != NULL && id > 0);
    assert(p->bytes > 0 && p->bytes <= MAX_BYTES);

    unsigned char data[MAX_BYTES];
    memset(data, value, p->bytes);
    uint64_t slot;
    CHECK(isam_record_insert(p->file, data, &slot));
    CHECK(slot == id);
}

static uint64_t fetch(struct isam_cursor *cursor, size_t bytes,
    size_t version, enum isam_mode mode)
{
    assert(cursor != NULL && bytes > 0 && bytes <= MAX_BYTES);
    assert(version <= ROUNDS);

    unsigned char data[MAX_BYTES], expected[MAX_BYTES];
    memset(data, 0, bytes);
    uint64_t id = UINT64_MAX;
    if (!isam_cursor_read(cursor, data, &id, mode)) {
        CHECK(errno == ENOENT);
        CHECK(id == UINT64_MAX);
        return 0;
    }

    CHECK(id > 0 && id <= 3 + ROUNDS);
    int value = id == 2 ? 100 + (int)version : (int)id;
    memset(expected, value, bytes);
    CHECK(memcmp(data, expected, bytes) == 0);
    return id;
}

enum traversal { DELETING, GAP, APPENDING };

/* A delete can remove slot 2 before a read. During append the
 * new tail is optional. */
static void walk(struct participant *p, struct isam_cursor *cursor,
    size_t round, enum traversal mode)
{
    assert(p != NULL && cursor != NULL && round < ROUNDS);
    assert(p->role == UP || p->role == DOWN);

    bool up = p->role == UP;
    bool appending = mode == APPENDING;
    bool first = true;
    uint64_t tail = 3 + round;
    uint64_t expected = up ? 1 : tail;
    enum isam_mode step = up ? ISAM_NEXT : ISAM_PREV;
    for (;;) {
        enum isam_mode op = first ? (up ? ISAM_FIRST : ISAM_LAST) : step;
        uint64_t id = fetch(cursor, p->bytes, round + appending, op);
        if (id == 0)
            break;

        if (!appending && expected == 2 && (mode == GAP || id != 2))
            expected = up ? 3 : 1;

        if (first && appending && !up && id == tail + 1)
            expected++;

        first = false;
        CHECK(id == expected && id > 0);
        expected = up ? id + 1 : id - 1;
    }

    CHECK(errno == ENOENT);
    CHECK(up ? (expected == tail + 1 || (appending && expected == tail + 2))
        : expected == 0);
    unsigned char data[MAX_BYTES];
    CHECK(!isam_cursor_read(cursor, data, NULL, step) && errno == ENODATA);
}

static struct isam_cursor *open_physical(struct participant *p)
{
    assert(p != NULL && p->file != NULL);
    assert(p->role == UP || p->role == DOWN);

    struct isam_cursor *cursor = isam_cursor_new();
    CHECK(cursor && isam_cursor_bind(cursor, p->file, ISAM_INDEX_PHYSICAL));
    return cursor;
}

static void *participate(void *arg)
{
    struct participant *p = arg;
    assert(p != NULL && p->file != NULL && p->gate != NULL);

    bool reader = p->role == UP || p->role == DOWN;
    struct isam_cursor *anchor = reader ? open_physical(p) : NULL;
    struct isam_cursor *scan = reader ? open_physical(p) : NULL;
    for (size_t i = 0; i < ROUNDS; i++) {
        if (reader) {
            CHECK(fetch(anchor, p->bytes, i, ISAM_FIRST) == 1);
            CHECK(fetch(anchor, p->bytes, i, ISAM_NEXT) == 2);
        }

        phase(p->gate);
        if (reader)
            walk(p, scan, i, DELETING);
        else if (p->role == WRITER)
            CHECK(isam_record_delete(p->file, 2));
        else
            CHECK(isam_unique_id(p->file, &p->ids[2 * i]));

        phase(p->gate);
        if (reader) {
            CHECK(fetch(anchor, p->bytes, i, ISAM_CURR) == 0);
            walk(p, scan, i, GAP);
        }

        phase(p->gate);
        if (p->role == WRITER)
            put(p, 2, 101 + (int)i);

        phase(p->gate);
        if (reader) {
            CHECK(fetch(anchor, p->bytes, i + 1, ISAM_CURR) == 2);
            walk(p, scan, i, APPENDING);
        } else if (p->role == WRITER)
            put(p, 4 + i, 4 + (int)i);
        else
            CHECK(isam_unique_id(p->file, &p->ids[2 * i + 1]));

        phase(p->gate);
    }

    if (reader) {
        CHECK(isam_cursor_unbind(scan));
        CHECK(isam_cursor_unbind(anchor));
        isam_cursor_free(scan);
        isam_cursor_free(anchor);
    }

    return NULL;
}

static void check_workers(struct isam_env *env, size_t bytes)
{
    assert(env != NULL && bytes > 0 && bytes <= MAX_BYTES);

    struct isam_schema *schema = isam_schema_new(bytes, bytes);
    CHECK(schema && build_and_close(env, "workers", schema));
    isam_schema_free(schema);
    pthread_barrier_t gate;
    THREAD(pthread_barrier_init(&gate, NULL, WORKERS));
    struct participant workers[WORKERS] = {0};
    pthread_t threads[WORKERS];
    for (size_t i = 0; i < WORKERS; i++) {
        struct participant *p = &workers[i];
        p->role = (enum role)i;
        p->gate = &gate;
        p->bytes = bytes;
        p->file = isam_file_new();
        CHECK(p->file && isam_file_bind(p->file, env, "workers"));
    }

    put(&workers[WRITER], 1, 1);
    put(&workers[WRITER], 2, 100);
    put(&workers[WRITER], 3, 3);
    for (size_t i = 0; i < WORKERS; i++)
        THREAD(pthread_create(&threads[i], NULL, participate, &workers[i]));

    for (size_t i = 0; i < WORKERS; i++)
        THREAD(pthread_join(threads[i], NULL));

    THREAD(pthread_barrier_destroy(&gate));
    for (size_t i = 0; i < 2 * ROUNDS; i++) {
        uint64_t a = workers[ISSUE_A].ids[i];
        uint64_t b = workers[ISSUE_B].ids[i];
        uint64_t first = 2 * i + 1;
        CHECK((a == first && b == first + 1) || (b == first && a == first + 1));
    }

    for (size_t i = 0; i < WORKERS; i++)
        CHECK(isam_file_unbind(workers[i].file));

    struct isam_file *file = workers[UP].file;
    CHECK(isam_file_bind(file, env, "workers"));
    uint64_t next;
    CHECK(isam_unique_id(file, &next) && next == 4 * ROUNDS + 1);
    struct isam_cursor *cursor = open_physical(&workers[UP]);
    CHECK(fetch(cursor, bytes, ROUNDS, ISAM_FIRST) == 1);
    for (uint64_t id = 2; id <= 3 + ROUNDS; id++)
        CHECK(fetch(cursor, bytes, ROUNDS, ISAM_NEXT) == id);

    CHECK(fetch(cursor, bytes, ROUNDS, ISAM_NEXT) == 0);
    CHECK(isam_cursor_unbind(cursor));
    isam_cursor_free(cursor);
    CHECK(isam_file_unbind(file));
    for (size_t i = 0; i < WORKERS; i++)
        isam_file_free(workers[i].file);

    check_pair("workers");
    printf("ISAM concurrent physical cursors, reuse and IDs (length %zu): OK\n", bytes);
}

/* Prepare the page stack with both handles idle. A real delete then
 * needs its top page for 510 record IDs. Reuse returns that page. */
static void check_page_boundary(struct worker *a, struct isam_file *b,
    struct isam_file *other, const struct isam_schema *schema, uint64_t depth)
{
    assert(a != NULL && a->file != NULL && b != NULL);
    assert(other != NULL && schema != NULL);
    assert(depth == 511 || depth == 1022);

    struct isam_env *env = other->env;
    const struct isam_io_ops *ops = isam_io_posix_ops();
    CHECK(build_and_close(env, "stack", schema));
    CHECK(isam_file_bind(a->file, env, "stack"));
    CHECK(isam_file_bind(b, env, "stack"));

    uint64_t id;
    const uint64_t end = ISAM_FIRST_DYNAMIC + depth;
    for (uint64_t i = ISAM_FIRST_DYNAMIC; i < end; i++)
        CHECK(isam_idx_page_alloc(ops, b->idx_fd, &id) && id == i);

    for (uint64_t i = ISAM_FIRST_DYNAMIC; i < end; i++)
        CHECK(isam_idx_page_release(ops, b->idx_fd, i));

    for (uint64_t i = 1; i <= PER_PAGE + 1; i++)
        CHECK(isam_record_insert(b, "x", &id) && id == i);

    for (uint64_t i = 1; i <= PER_PAGE; i++)
        CHECK(isam_record_delete(b, i));

    a->target = PER_PAGE + 1;
    a->page_top = true;
    a->op = PUSH_PAGE;
    compete(a, b, other, INSERT_BYTE, &id);
    CHECK(a->short_write && id == a->target);
    check_byte(b, id, 'B');

    CHECK(isam_record_delete(b, id));
    a->op = POP_PAGE;
    compete(a, b, other, DELETE_TARGET, &id);
    CHECK(a->short_write && a->result == a->target);
    a->page_top = false;

    /* A fails before mutation. B must still receive the same slot. */
    a->op = FAIL_PEEK;
    compete(a, b, other, INSERT_BYTE, &id);
    CHECK(id == a->target);
    check_byte(b, id, 'B');
    CHECK(isam_file_unbind(a->file));
    CHECK(isam_file_unbind(b));

    char path[sizeof directory + sizeof "/stack"];
    snprintf(path, sizeof path, "%s/stack", directory);
    struct isam_check_error error;
    CHECK(isam_check_pair(ops, path, &error));
    CHECK(isam_file_bind(b, env, "stack"));
    struct isam_idx_header header;
    uint64_t pages;
    CHECK(isam_idx_read_metadata(ops, b->idx_fd, &header, &pages));
    CHECK(pages == end);
    for (uint64_t i = PER_PAGE; i > 0; i--)
        CHECK(isam_record_insert(b, "R", &id) && id == i);

    for (uint64_t i = end; i > ISAM_FIRST_DYNAMIC; i--)
        CHECK(isam_idx_page_alloc(ops, b->idx_fd, &id) && id == i - 1);

    for (uint64_t i = ISAM_FIRST_DYNAMIC; i < end; i++)
        CHECK(isam_idx_page_release(ops, b->idx_fd, i));

    CHECK(isam_file_unbind(b));
    check_pair("stack");
}

static void *replace_user(void *arg)
{
    assert(arg != NULL);

    struct worker *p = arg;
    uint64_t slot;
    meet(p);
    CHECK(isam_record_delete_key(p->file, "42??"));
    CHECK(isam_record_insert(p->file, "97zz", &slot) && slot == 1);
    meet(p);
    return NULL;
}

static void check_stale_delete(struct isam_env *env)
{
    assert(env != NULL);

    static const struct isam_table_spec users = {
        .name = "users", .min_len = 4, .max_len = 4,
        .indexes = {
            [1] = { .flags = ISAM_INDEX_UNIQUE, .parts = {{
                .part_len = 2, .key_type = ISAM_KEY_BYTES
            }}},
            [64] = { .flags = ISAM_INDEX_UNIQUE, .parts = {{
                .record_offset = 2, .part_len = 2, .key_type = ISAM_KEY_BYTES
            }}}
        }
    };
    struct isam_file *file = isam_file_build_from_spec(env, &users);
    struct worker writer = { .file = isam_file_open(env, users.name) };
    CHECK(file && writer.file);
    THREAD(pthread_barrier_init(&writer.gate, NULL, 2));
    uint64_t slot;
    CHECK(isam_record_insert(file, "42aa", &slot) && slot == 1);
    pthread_t thread;
    THREAD(pthread_create(&thread, NULL, replace_user, &writer));
    char row[4] = "42";
    CHECK(isam_record_find(file, 1, row, &slot) && slot == 1);
    meet(&writer);
    meet(&writer);
    CHECK(!isam_record_update(file, slot, row) && errno == EINVAL);
    CHECK(!isam_record_update_key(file, row) && errno == ENOENT);
    CHECK(!isam_record_delete_key(file, row) && errno == ENOENT);
    CHECK(!memcmp(row, "42aa", 4));
    CHECK(!isam_record_find(file, 64, row, &slot) && errno == ENOENT);
    CHECK(isam_record_get(file, 1, row) && !memcmp(row, "97zz", 4));
    CHECK(isam_record_find(file, 1, row, &slot) && slot == 1);
    CHECK(isam_record_find(file, 64, row, &slot) && slot == 1);
    THREAD(pthread_join(thread, NULL));
    THREAD(pthread_barrier_destroy(&writer.gate));
    CHECK(isam_file_close(writer.file) && isam_file_close(file));
    check_pair(users.name);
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
    CHECK(isam_env_bind(env, directory));
    check_stale_delete(env);
    CHECK(build_and_close(env, "data", schema));
    CHECK(build_and_close(env, "other", schema));
    CHECK(isam_file_bind(a.file, env, "data"));
    CHECK(isam_file_bind(b, env, "data"));
    CHECK(isam_file_bind(other, env, "other"));

    uint64_t second, slot;
    a.op = ISSUE;
    compete(&a, b, other, NEXT_ID, &second);
    uint64_t first = a.result;
    a.op = INSERT_SLOT;
    compete(&a, b, other, INSERT_BYTE, &slot);
    CHECK(first == 1 && second == 2 && a.result == 1 && slot == 2);

    CHECK(isam_file_unbind(a.file));
    CHECK(isam_file_unbind(b));

    CHECK(isam_file_bind(a.file, env, "data"));
    CHECK(isam_file_bind(b, env, "data"));
    check_byte(b, a.result, 'A');
    check_byte(b, slot, 'B');
    CHECK(isam_unique_id(b, &second) && second == 17);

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
    CHECK(!isam_record_get(b, 1, &value) && errno == EAGAIN);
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

    /* Pause at the next reservation write, not a cache hit. */
    CHECK(isam_set_unique(b, 33));
    a.op = ISSUE;
    compete(&a, b, other, RAISE_FLOOR, &second);
    CHECK(a.result == 33);
    CHECK(isam_unique_id(b, &second) && second == 100);
    CHECK(isam_set_unique(b, UINT64_MAX));
    compete(&a, b, other, EXHAUSTED, &second);
    CHECK(a.result == UINT64_MAX);

    CHECK(isam_file_unbind(b));
    a.op = APPEND;
    compete(&a, b, other, OPEN, &slot);
    CHECK(a.partial && a.result == 4);
    check_byte(b, 4, 'C');
    CHECK(isam_file_unbind(b));
    CHECK(isam_file_unbind(a.file));

    check_stack(&a, b, other, schema);
    check_page_boundary(&a, b, other, schema, 511);
    check_page_boundary(&a, b, other, schema, 1022);
    isam_schema_free(schema);
    schema = isam_schema_new(8, 8);
    CHECK(schema && build_and_close(env, "wide", schema));
    CHECK(isam_file_bind(a.file, env, "wide"));
    CHECK(isam_file_bind(b, env, "wide"));
    CHECK(isam_record_insert(b, "oldbytes", &slot) && slot == 1);
    a.op = REPLACE;
    compete(&a, b, other, FETCH, &slot);
    CHECK(isam_record_update(b, 1, "oldbytes"));
    compete(&a, b, other, SCAN, &slot);
    CHECK(isam_file_unbind(a.file));
    CHECK(isam_file_unbind(b));
    check_pair("wide");

    /* A writes three bytes and fails while B is waiting for the latch. */
    const enum request blocked[] = { FAILED_GET, FAILED_UPDATE, FAILED_OPEN };
    for (size_t i = 0; i < sizeof blocked / sizeof blocked[0]; i++) {
        CHECK(build_and_close(env, "fault", schema));
        CHECK(isam_file_bind(a.file, env, "fault"));
        if (blocked[i] != FAILED_OPEN)
            CHECK(isam_file_bind(b, env, "fault"));

        CHECK(isam_record_insert(a.file, "oldbytes", &slot));
        struct isam_cursor *scan = isam_cursor_open(a.file,
            ISAM_INDEX_PHYSICAL);
        CHECK(scan && isam_cursor_start(scan, NULL, 0, ISAM_FIRST));
        a.op = FAIL_UPDATE;
        compete(&a, b, other, blocked[i], &slot);
        char row[8] = {0};
        uint64_t current = 0;
        CHECK(!isam_cursor_read(scan, row, &current, ISAM_CURR) && errno == EIO);
        CHECK(current == 0 && row[0] == 0);
        CHECK(!isam_cursor_read(scan, row, NULL, ISAM_NEXT) && errno == EIO);
        CHECK(isam_cursor_close(scan));
        CHECK(a.partial);
        if (blocked[i] != FAILED_OPEN)
            CHECK(isam_file_unbind(b));

        CHECK(!isam_file_bind(b, env, "./fault") && errno == EIO);
        CHECK(!isam_record_delete(a.file, slot) && errno == EIO);
        CHECK(!isam_set_unique(a.file, 100) && errno == EIO);
        CHECK(!isam_unique_id(a.file, &slot) && errno == EIO && slot == 1);
        a.other_id++;
        CHECK(isam_unique_id(other, &slot) && slot == a.other_id);
        CHECK(isam_file_unbind(a.file));
        /* An interrupted payload update can pass a structural check. */
        check_pair("fault");
    }

    CHECK(isam_file_unbind(other));

    static const size_t lengths[] = { 1, 127, 4095, 4096, 4097, MAX_BYTES };
    for (size_t i = 0; i < sizeof lengths / sizeof lengths[0]; i++)
        check_workers(env, lengths[i]);

    CHECK(isam_env_unbind(env));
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
