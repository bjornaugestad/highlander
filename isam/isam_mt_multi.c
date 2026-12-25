#include "isam_check_internal.h"
#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifdef CHECK_ISAM
#include "isam_mt_jitter.h"
#ifdef ISAM_PROFILE
#include "isam_profile.h"
#endif

enum { USERS, POSTS, COMMENTS, VOTES, TABLES };
enum { WRITERS = 6, SCANNER = WRITERS, REOPENER, WORKERS, MAX_BYTES = 1024 };
static const char *const names[] = { "users", "posts", "comments", "votes" };
static const size_t bytes[] = { 128, 512, 1024, 32 };
static char directory[] = "./isam-multi-XXXXXX";
static struct isam_env *env;
static size_t rounds;
static pthread_barrier_t ready, release, start;
static sem_t finished;

enum action { IDLE, OPEN, CLOSE, INSERT, GET, UPDATE, DELETE, ISSUE, SCAN, PAUSED };
_Static_assert(TABLES <= 10 && PAUSED < 10, "Progress fields must fit one digit");
static const char *const actions[] = {
    "idle", "open", "close", "insert", "get", "update", "delete",
    "unique ID", "cursor", "paused write"
};

struct worker {
    size_t index;
    struct isam_file *file[TABLES];
    pthread_t thread;
    _Atomic size_t progress;
    struct jitter jitter;
#ifdef ISAM_PROFILE
    struct profile profile;
#endif
    uint64_t *ids[TABLES];
    size_t count[TABLES];
};

static struct worker workers[WORKERS];

static void dump(void)
{
    fprintf(stderr, "Fixture retained at %s\n", directory);
    for (size_t i = 0; i < WORKERS; i++) {
        size_t state = atomic_load(&workers[i].progress);
        if (state % 10 == IDLE)
            continue;

        fprintf(stderr, "worker=%zu step=%zu table=%s operation=%s\n",
            i, state / 100, names[state / 10 % 10], actions[state % 10]);
    }
}

static void report(int line, const char *expr, int cause)
{
    assert(expr != NULL);

    fprintf(stderr, "isam_mt_multi:%d: %s (errno=%d)\n", line, expr, cause);
    dump();
    fflush(stderr);
    _Exit(EXIT_FAILURE);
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

/* One writer per diagnostic slot. The two low digits identify the
 * table and operation. Never take a library lock to report a stall. */
static void mark(struct worker *p, size_t table, enum action op)
{
    assert(p != NULL && table < TABLES && op <= PAUSED);

#ifdef ISAM_PROFILE
    static const enum profile_event events[] = {
        [OPEN] = HOLD_OPEN, [INSERT] = HOLD_INSERT, [GET] = HOLD_GET,
        [UPDATE] = HOLD_UPDATE, [DELETE] = HOLD_DELETE,
        [ISSUE] = HOLD_ID, [SCAN] = HOLD_CURSOR
    };
    if (op != IDLE && op != CLOSE && op != PAUSED)
        profile_operation(events[op]);

#endif
    size_t step = atomic_load(&p->progress) / 100 + 1;
    atomic_store(&p->progress, step * 100 + table * 10 + op);
    if (op != IDLE && op != PAUSED)
        jitter_call();
}

static void *watch(void *arg)
{
    assert(arg == NULL);

    (void)arg;
    for (;;) {
        size_t before[WORKERS];
        for (size_t i = 0; i < WORKERS; i++)
            before[i] = atomic_load(&workers[i].progress);

        struct timespec until;
        CHECK(clock_gettime(CLOCK_REALTIME, &until) == 0);
        until.tv_sec += 30;
        int rc;
        do {
            rc = sem_timedwait(&finished, &until);
        } while (rc != 0 && errno == EINTR);

        if (rc == 0)
            return NULL;

        CHECK(errno == ETIMEDOUT);
        bool changed = false;
        for (size_t i = 0; i < WORKERS; i++) {
            size_t now = atomic_load(&workers[i].progress);
            if (now != before[i])
                changed = true;
            else if (now % 10 != IDLE)
                report(__LINE__, "worker stalled", ETIMEDOUT);

        }

        if (!changed)
            report(__LINE__, "no progress", ETIMEDOUT);

    }
}

static void meet(pthread_barrier_t *gate)
{
    assert(gate != NULL);

    int rc = pthread_barrier_wait(gate);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

/* Pause A inside UPDATE. B must encounter the same latch for
 * UPDATE, and a third worker must encounter it during open. */
static _Thread_local bool pause_write;
static _Thread_local bool probe_read;
static _Thread_local bool probe_write;

static status_t write_at(void *context, int fd, off_t offset,
    const void *src, size_t len, size_t *written)
{
    assert(context == NULL && fd >= 0 && offset >= 0);
    assert(src != NULL && len > 0 && written != NULL);

    if (pause_write) {
        pause_write = false;
        mark(&workers[0], USERS, PAUSED);
        meet(&ready);
        meet(&release);
    }

    return jitter_write(context, fd, offset, src, len, written);
}

int __real_pthread_rwlock_rdlock(pthread_rwlock_t *lock);
int __real_pthread_rwlock_wrlock(pthread_rwlock_t *lock);
int __wrap_pthread_rwlock_rdlock(pthread_rwlock_t *lock);
int __wrap_pthread_rwlock_wrlock(pthread_rwlock_t *lock);

int __wrap_pthread_rwlock_rdlock(pthread_rwlock_t *lock)
{
    assert(lock != NULL);

    if (probe_read) {
        probe_read = false;
        CHECK(lock == &workers[0].file[USERS]->shared->latch);
        CHECK(pthread_rwlock_tryrdlock(lock) == EBUSY);
        meet(&ready);
    }

#ifdef ISAM_PROFILE
    return profile_lock(lock, false);
#else
    return __real_pthread_rwlock_rdlock(lock);
#endif
}

int __wrap_pthread_rwlock_wrlock(pthread_rwlock_t *lock)
{
    assert(lock != NULL);

    if (probe_write) {
        probe_write = false;
        CHECK(lock == &workers[0].file[USERS]->shared->latch);
        CHECK(pthread_rwlock_trywrlock(lock) == EBUSY);
        meet(&ready);
    }

#ifdef ISAM_PROFILE
    return profile_lock(lock, true);
#else
    return __real_pthread_rwlock_wrlock(lock);
#endif
}

#ifdef ISAM_PROFILE
int __wrap_pthread_rwlock_unlock(pthread_rwlock_t *lock);

int __wrap_pthread_rwlock_unlock(pthread_rwlock_t *lock)
{
    assert(lock != NULL);

    return profile_unlock(lock);
}
#endif

static void reopen(struct worker *p, size_t t)
{
    assert(p != NULL && t < TABLES);

    mark(p, t, CLOSE);
    CHECK(isam_file_close(p->file[t]));
    mark(p, t, OPEN);
    CHECK(isam_file_open(p->file[t], env, names[t]));
}

static void check_record(struct worker *p, size_t t, uint64_t id,
    const unsigned char *expected)
{
    assert(p != NULL && t < TABLES && id > 0 && expected != NULL);

    unsigned char data[MAX_BYTES];
    size_t len;
    mark(p, t, GET);
    CHECK(isam_record_get(p->file[t], id, data, sizeof data, &len));
    CHECK(len == bytes[t] && memcmp(data, expected, len) == 0);
}

/* Each writer owns its temporary slot until delete. No other
 * writer has a reason to touch it, even if the number is reused. */
static void crud(struct worker *p, size_t t, size_t round)
{
    assert(p != NULL && t < TABLES && round <= rounds);

    unsigned char data[MAX_BYTES];
    memset(data, (int)(1 + p->index + WORKERS * t), bytes[t]);
    memcpy(data, &round, sizeof round);
    struct isam_file *file = p->file[t];
    uint64_t id;
    mark(p, t, INSERT);
    CHECK(isam_record_insert(file, data, bytes[t], &id));
    CHECK(id > 1 && id <= (t == VOTES ? 3 : 5));
    check_record(p, t, id, data);
    data[bytes[t] - 1] ^= 0xff;
    mark(p, t, UPDATE);
    CHECK(isam_record_update(file, id, data, bytes[t]));
    check_record(p, t, id, data);
    mark(p, t, DELETE);
    CHECK(isam_record_delete(file, id));
}

static void *controlled(void *arg)
{
    struct worker *p = arg;
    assert(p != NULL && p->index < 5);

    if (p->index < 2) {
        unsigned char data[MAX_BYTES];
        memset(data, p->index == 0 ? 'A' : 'B', bytes[USERS]);
        pause_write = p->index == 0;
        probe_write = p->index == 1;
        mark(p, USERS, UPDATE);
        CHECK(isam_record_update(p->file[USERS], 1, data, bytes[USERS]));
        CHECK(!pause_write && !probe_write);
    } else if (p->index == 2) {
        probe_read = true;
        reopen(p, USERS);
        CHECK(!probe_read);
    } else if (p->index == 3)
        crud(p, COMMENTS, 0);
    else
        reopen(p, POSTS);

    mark(p, USERS, IDLE);
    return NULL;
}

static void check_progress(void)
{
    THREAD(pthread_barrier_init(&ready, NULL, 2));
    THREAD(pthread_barrier_init(&release, NULL, 2));
    for (size_t i = 0; i < 5; i++) {
        THREAD(pthread_create(&workers[i].thread, NULL, controlled, &workers[i]));
        if (i < 3)
            meet(&ready);

    }

    THREAD(pthread_join(workers[3].thread, NULL));
    THREAD(pthread_join(workers[4].thread, NULL));
    meet(&release);
    for (size_t i = 0; i < 3; i++)
        THREAD(pthread_join(workers[i].thread, NULL));

    THREAD(pthread_barrier_destroy(&ready));
    THREAD(pthread_barrier_destroy(&release));
    unsigned char data[MAX_BYTES];
    memset(data, 'B', bytes[USERS]);
    check_record(&workers[0], USERS, 1, data);
    puts("ISAM blocked users update and open, independent comments and posts: OK");
}

static void sentinel(size_t t, unsigned char *data)
{
    assert(t < TABLES && data != NULL);

    memset(data, t == USERS ? 'B' : (int)t + 10, bytes[t]);
}

static void scan(struct worker *p, size_t t)
{
    assert(p != NULL && t < TABLES);

    mark(p, t, SCAN);
    struct isam_cursor *cursor = isam_cursor_new();
    CHECK(cursor && isam_cursor_open(cursor, p->file[t],
        ISAM_INDEX_PHYSICAL, ISAM_CURSOR_ASCENDING));
    CHECK(isam_cursor_first(cursor));
    unsigned char data[MAX_BYTES], expected[MAX_BYTES];
    size_t len;
    uint64_t id;
    CHECK(isam_cursor_get(cursor, &id, data, sizeof data, &len));
    sentinel(t, expected);
    CHECK(id == 1 && len == bytes[t] && memcmp(data, expected, len) == 0);
    while (isam_cursor_next(cursor)) {
        uint64_t next;
        if (!isam_cursor_get(cursor, &next, data, sizeof data, &len)) {
            CHECK(errno == ENOENT);
            continue;
        }

        CHECK(next > id && next <= WRITERS + 1 && len == bytes[t]);
        id = next;
    }

    CHECK(errno == ENOENT);
    CHECK(isam_cursor_close(cursor));
    isam_cursor_free(cursor);
}

enum { PERIOD = 64 };
static const size_t routes[WRITERS][4] = {
    { USERS, POSTS, COMMENTS, TABLES }, { COMMENTS, POSTS, USERS, TABLES },
    { POSTS, VOTES, TABLES }, { VOTES, POSTS, TABLES },
    { USERS, COMMENTS, TABLES }, { COMMENTS, USERS, TABLES }
};

static void *run(void *arg)
{
    struct worker *p = arg;
    assert(p != NULL && p->index < WORKERS);

    jitter_start(&p->jitter, p->index);
    meet(&start);
#ifdef ISAM_PROFILE
    profile_start();
#endif
    for (size_t i = 0; i < rounds; i++) {
        if (p->index == SCANNER) {
            scan(p, i % TABLES);
            continue;
        }

        if (p->index == REOPENER) {
            reopen(p, TABLES - 1 - i % TABLES);
            continue;
        }

        const size_t *route = routes[p->index];
        for (size_t j = 0; route[j] != TABLES; j++) {
            size_t t = route[j];
            crud(p, t, i + 1);
            if (i % PERIOD == 0) {
                mark(p, t, ISSUE);
                CHECK(isam_unique_id(p->file[t], &p->ids[t][p->count[t]]));
                p->count[t]++;
            }
        }
    }

    mark(p, USERS, IDLE);
#ifdef ISAM_PROFILE
    profile_stop(&p->profile);
#endif
    return NULL;
}

static void verify(size_t t)
{
    assert(t < TABLES);

    char path[128];
    int n = snprintf(path, sizeof path, "%s/%s", directory, names[t]);
    CHECK(n > 0 && (size_t)n + sizeof ".dat" <= sizeof path);
    struct isam_check_error error;
    CHECK(isam_check_pair(isam_io_posix_ops(), path, &error));
    size_t batches = (rounds + PERIOD - 1) / PERIOD;
    size_t total = batches * (t == VOTES ? 2 : 4);
    bool *seen = calloc(total + 1, sizeof *seen);
    CHECK(seen != NULL);
    for (size_t i = 0; i < WRITERS; i++) {
        struct worker *p = &workers[i];
        uint64_t last = 0;
        for (size_t j = 0; j < p->count[t]; j++) {
            uint64_t id = p->ids[t][j];
            CHECK(id > last && id <= total && !seen[id]);
            seen[id] = true;
            last = id;
        }

        free(p->ids[t]);
    }

    for (size_t i = 1; i <= total; i++)
        CHECK(seen[i]);

    free(seen);
    struct isam_file *file = isam_file_new();
    CHECK(file && isam_file_open(file, env, names[t]));
    uint64_t next;
    CHECK(isam_unique_id(file, &next) && next == total + 1);
    unsigned char expected[MAX_BYTES], data[MAX_BYTES];
    sentinel(t, expected);
    size_t len;
    CHECK(isam_record_get(file, 1, data, sizeof data, &len));
    CHECK(len == bytes[t] && memcmp(data, expected, len) == 0);
    struct isam_cursor *cursor = isam_cursor_new();
    CHECK(cursor && isam_cursor_open(cursor, file,
        ISAM_INDEX_PHYSICAL, ISAM_CURSOR_ASCENDING));
    CHECK(isam_cursor_first(cursor));
    CHECK(!isam_cursor_next(cursor) && errno == ENOENT);
    CHECK(isam_cursor_close(cursor));
    isam_cursor_free(cursor);
    CHECK(isam_file_close(file));
    isam_file_free(file);
    strcpy(path + n, ".dat");
    CHECK(unlink(path) == 0);
    strcpy(path + n, ".idx");
    CHECK(unlink(path) == 0);
}

int main(int argc, char **argv)
{
    if (argc != 2 && argc != 4) {
        fprintf(stderr, "usage: %s rounds [seed jitter]\n", argv[0]);
        return EXIT_FAILURE;
    }

#ifdef ISAM_PROFILE
    const char *mode = getenv("MT_SYNC");
    if (mode == NULL)
        mode = "fsync";

    if (!profile_configure(mode)) {
        fprintf(stderr, "MT_SYNC must be fsync, fdatasync or none\n");
        return EXIT_FAILURE;
    }

    printf("ISAM mtmulti: MT_SYNC=%s%s\n", mode,
        strcmp(mode, "none") == 0 ? " (non-durable control)" : "");
#endif
    rounds = number(argv[1], TABLES, 1000000);
    if (argc == 4) {
        jitter_seed = number(argv[2], 0, UINT32_MAX);
        jitter_enabled = number(argv[3], 0, 1) == 1;
    }

    CHECK(mkdtemp(directory) != NULL);
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.write_at = write_at;
    if (jitter_enabled)
        ops.read_at = jitter_read;

    env = isam_env_new();
    CHECK(env != NULL);
    isam_env_set_io_ops(env, &ops);
    CHECK(isam_env_open(env, directory));
    CHECK(sem_init(&finished, 0, 0) == 0);
    pthread_t monitor;
    THREAD(pthread_create(&monitor, NULL, watch, NULL));
    for (size_t t = 0; t < TABLES; t++) {
        struct isam_schema *schema = isam_schema_new(bytes[t], bytes[t]);
        CHECK(schema && isam_file_create(env, names[t], schema));
        isam_schema_free(schema);
        for (size_t i = 0; i < WORKERS; i++) {
            struct worker *p = &workers[i];
            p->index = i;
            p->file[t] = isam_file_new();
            CHECK(p->file[t] && isam_file_open(p->file[t], env, names[t]));
            if (i < WRITERS) {
                p->ids[t] = calloc((rounds + PERIOD - 1) / PERIOD, sizeof(uint64_t));
                CHECK(p->ids[t] != NULL);
            }
        }

        unsigned char data[MAX_BYTES];
        sentinel(t, data);
        uint64_t id;
        CHECK(isam_record_insert(workers[0].file[t], data, bytes[t], &id) && id == 1);
    }

    check_progress();
    THREAD(pthread_barrier_init(&start, NULL, WORKERS));
    for (size_t i = 0; i < WORKERS; i++)
        THREAD(pthread_create(&workers[i].thread, NULL, run, &workers[i]));

    for (size_t i = 0; i < WORKERS; i++)
        THREAD(pthread_join(workers[i].thread, NULL));

    THREAD(pthread_barrier_destroy(&start));
#ifdef ISAM_PROFILE
    struct profile summary = {0};
#endif
    struct jitter total = {0};
    for (size_t i = 0; i < WORKERS; i++) {
        jitter_collect(&total, &workers[i].jitter);
#ifdef ISAM_PROFILE
        profile_collect(&summary, &workers[i].profile);
#endif
        for (size_t t = 0; t < TABLES; t++) {
            CHECK(isam_file_close(workers[i].file[t]));
            isam_file_free(workers[i].file[t]);
        }
    }

    jitter_report(&total);
#ifdef ISAM_PROFILE
    /* Four visits each to users, posts and comments, two to votes. */
    size_t ids = 14 * ((rounds + PERIOD - 1) / PERIOD);
    CHECK(summary.item[PROFILE_SYNC].calls == ids);
    CHECK(summary.item[HOLD_OPEN].calls == rounds);
    CHECK(summary.item[HOLD_ID].calls == ids);
    CHECK(summary.item[HOLD_CURSOR].calls >= 3 * rounds);
    CHECK(summary.item[HOLD_GET].calls == 28 * rounds);
    CHECK(summary.item[HOLD_INSERT].calls == 14 * rounds);
    CHECK(summary.item[HOLD_UPDATE].calls == 14 * rounds);
    CHECK(summary.item[HOLD_DELETE].calls == 14 * rounds);
    CHECK(summary.item[PROFILE_WRITE].calls == 3 * 14 * rounds + ids);
    profile_report(&summary, "mtmulti");
#endif
    for (size_t t = 0; t < TABLES; t++)
        verify(t);

    CHECK(isam_env_close(env));
    isam_env_free(env);
    CHECK(sem_post(&finished) == 0);
    THREAD(pthread_join(monitor, NULL));
    CHECK(sem_destroy(&finished) == 0);
    CHECK(rmdir(directory) == 0);
    printf("ISAM four tables, eight workers, %zu rounds, IDs and reopen: OK\n", rounds);
    return EXIT_SUCCESS;
}
#endif
