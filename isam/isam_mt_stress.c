#include "isam_check_internal.h"
#include "isam_dat.h"
#include "isam_env_internal.h"
#include <inttypes.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef CHECK_ISAM
#include "isam_mt_jitter.h"
#ifdef ISAM_PROFILE
#include "isam_profile.h"
#endif

enum { INITIAL = 512, WORDS = 128 };
enum operation { INSERT, GET, UPDATE, DELETE };

struct event {
    enum operation op;
    bool found;
    uint64_t id;
    uint64_t stamp;
    size_t worker;
};

struct workload {
    pthread_barrier_t start;
    struct event **order;
    _Atomic size_t count;
    size_t threads;
    size_t operations;
    _Atomic uint64_t high;
};

struct worker {
    struct workload *work;
    struct isam_file *file;
    struct event *log;
    pthread_t thread;
    size_t index;
    uint32_t random;
    struct jitter jitter;
#ifdef ISAM_PROFILE
    struct profile profile;
#endif
};

static char directory[] = "./isam-stress-XXXXXX";
static _Thread_local size_t step;
static _Thread_local struct event current;

static void report(int line, const char *expr, int cause)
{
    assert(expr != NULL);

    fprintf(stderr, "isam_mt_stress:%d step=%zu worker=%zu op=%d"
        " slot=%" PRIu64 " stamp=%" PRIu64 " errno=%d: %s\n"
        "Fixture retained at %s\n", line, step, current.worker,
        current.op, current.id, current.stamp, cause, expr, directory);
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

/* The stamp identifies one write across all workers, even after reuse. */
static void fill(uint64_t *record, uint64_t stamp)
{
    assert(record != NULL && stamp != 0);

    record[0] = stamp;
    uint64_t pattern = stamp * UINT64_C(0xd6e8feb86659fd93);
    for (size_t i = 1; i < WORDS; i++)
        record[i] = pattern + i * UINT64_C(0x9e3779b97f4a7c15);
}

static uint64_t read_stamp(struct isam_file *p, uint64_t id)
{
    assert(p != NULL && id != 0);

    uint64_t record[WORDS], expected[WORDS];
    size_t len = 0;
    if (!isam_record_get(p, id, record, sizeof record, &len)) {
        CHECK(errno == ENOENT && len == 0);
        return 0;
    }

    CHECK(len == sizeof record && record[0] != 0);
    fill(expected, record[0]);
    CHECK(memcmp(record, expected, sizeof record) == 0);
    return record[0];
}

/* Capture order before release, even if a worker is descheduled
 * on return. Readers can overlap and reserve distinct log entries.
 * Only an exclusive inserter advances the target range. */
static _Thread_local struct workload *active;
static _Thread_local struct event *pending;

#ifdef ISAM_PROFILE
static bool scale;

int __wrap_pthread_rwlock_rdlock(pthread_rwlock_t *lock);
int __wrap_pthread_rwlock_wrlock(pthread_rwlock_t *lock);

int __wrap_pthread_rwlock_rdlock(pthread_rwlock_t *lock)
{
    assert(lock != NULL);

    return profile_lock(lock, false);
}

int __wrap_pthread_rwlock_wrlock(pthread_rwlock_t *lock)
{
    assert(lock != NULL);

    return profile_lock(lock, true);
}
#endif

int __real_pthread_rwlock_unlock(pthread_rwlock_t *lock);
int __wrap_pthread_rwlock_unlock(pthread_rwlock_t *lock);

int __wrap_pthread_rwlock_unlock(pthread_rwlock_t *lock)
{
    assert(lock != NULL);

    if (active != NULL) {
        step = atomic_fetch_add(&active->count, 1);
        CHECK(step < active->operations);
        active->order[step] = pending;
        if (pending->op == INSERT && pending->id > active->high)
            active->high = pending->id;

        active = NULL;
    }

#ifdef ISAM_PROFILE
    return profile_unlock(lock);
#else
    return __real_pthread_rwlock_unlock(lock);
#endif
}

static void execute(struct worker *p, struct event *e)
{
    assert(p != NULL && p->file != NULL && p->work != NULL);
    assert(e != NULL && e->stamp > 0);

    struct workload *w = p->work;
    uint64_t record[WORDS];
    if (e->op == INSERT || e->op == UPDATE)
        fill(record, e->stamp);

    if (e->op != INSERT)
        e->id = 1 + p->random % w->high;

    current = *e;
    pending = e;
    active = w;
#ifdef ISAM_PROFILE
    static const enum profile_event events[] = {
        [INSERT] = HOLD_INSERT, [GET] = HOLD_GET,
        [UPDATE] = HOLD_UPDATE, [DELETE] = HOLD_DELETE
    };
    profile_operation(events[e->op]);
#endif
    switch (e->op) {
    case INSERT:
        CHECK(isam_record_insert(p->file, record, sizeof record, &e->id));
        CHECK(e->id > 0 && e->id <= w->high);
        break;
    case GET:
        e->stamp = read_stamp(p->file, e->id);
        break;
    case UPDATE:
        e->found = isam_record_update(p->file, e->id, record, sizeof record) != NULL;
        CHECK(e->found || errno == ENOENT);
        break;
    case DELETE:
        e->found = isam_record_delete(p->file, e->id) != NULL;
        CHECK(e->found || errno == ENOENT);
        break;
    }

    CHECK(active == NULL);
}

static void *run(void *arg)
{
    struct worker *p = arg;
    assert(p != NULL && p->work != NULL && p->log != NULL);

    static const enum operation roles[] = {
        INSERT, INSERT, GET, UPDATE, DELETE, DELETE, GET, UPDATE
    };
    struct workload *w = p->work;
    jitter_start(&p->jitter, p->index);
    int rc = pthread_barrier_wait(&w->start);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
#ifdef ISAM_PROFILE
    profile_start();
#endif

    size_t n = 0;
    for (size_t i = p->index; i < w->operations; i += w->threads) {
        p->random = p->random * UINT32_C(1664525) + UINT32_C(1013904223);
        struct event *e = &p->log[n];
        size_t role = w->threads < 5 ? p->index + n : p->index;
#ifdef ISAM_PROFILE
        if (scale)
            role = p->index + n;

#endif
        e->op = roles[role % (sizeof roles / sizeof roles[0])];
        e->worker = p->index;
        e->stamp = INITIAL + i + 1;
        jitter_call();
        execute(p, e);
        n++;
    }

#ifdef ISAM_PROFILE
    profile_stop(&p->profile);
#endif
    return NULL;
}

/* Independent LIFO model. Only replay after every worker has joined. */
static void verify(const struct workload *w, struct isam_file *file,
    const char *dat)
{
    assert(w != NULL && file != NULL && dat != NULL);

    CHECK(w->count == w->operations);
    size_t capacity = INITIAL + w->operations + 1;
    uint64_t *live = calloc(capacity, sizeof *live);
    uint64_t *stack = calloc(capacity, sizeof *stack);
    CHECK(live != NULL && stack != NULL);
    uint64_t high = INITIAL;
    for (uint64_t i = 1; i <= high; i++)
        live[i] = i;

    size_t depth = 0, reused = 0;
    size_t expected_enoent[4] = {0};
    size_t counts[4] = {0};
    for (step = 0; step < w->count; step++) {
        CHECK(w->order[step] != NULL);
        current = *w->order[step];
        uint64_t id = current.id;
        CHECK(id > 0 && id < capacity);
        counts[current.op]++;
        if (current.op == INSERT) {
            uint64_t expected;
            if (depth != 0) {
                expected = stack[--depth];
                reused++;
            } else
                expected = ++high;

            CHECK(id == expected && live[id] == 0);
            live[id] = current.stamp;
            continue;
        }

        CHECK(id <= high);
        if (live[id] == 0)
            expected_enoent[current.op]++;

        if (current.op == GET) {
            CHECK(current.stamp == live[id]);
            continue;
        }

        CHECK(current.found == (live[id] != 0));
        if (!current.found)
            continue;

        if (current.op == UPDATE)
            live[id] = current.stamp;
        else {
            live[id] = 0;
            stack[depth++] = id;
        }
    }

    struct stat st;
    CHECK(stat(dat, &st) == 0 && st.st_size >= 0);
    CHECK((uint64_t)st.st_size == ISAM_DAT_PREFIX_LEN +
        high * (1 + WORDS * sizeof(uint64_t)));
    uint64_t live_count = 0;
    for (uint64_t id = 1; id <= high; id++) {
        current = (struct event){ .op = GET, .id = id, .stamp = live[id] };
        uint64_t stamp = read_stamp(file, id);
        CHECK(stamp == live[id]);
        live_count += stamp != 0;
    }

    CHECK(high == live_count + depth);
    CHECK(high + reused == INITIAL + counts[INSERT]);
    CHECK(reused + depth + expected_enoent[DELETE] == counts[DELETE]);

    size_t total = expected_enoent[GET] + expected_enoent[UPDATE] +
        expected_enoent[DELETE];
    printf("INSERT=%zu GET=%zu UPDATE=%zu DELETE=%zu\n",
        counts[INSERT], counts[GET], counts[UPDATE], counts[DELETE]);
    printf("expected_enoent=%zu (GET=%zu UPDATE=%zu DELETE=%zu): OK\n",
        total, expected_enoent[GET], expected_enoent[UPDATE], expected_enoent[DELETE]);
    printf("slots=%" PRIu64 " live=%" PRIu64 " free=%zu reused=%zu: OK\n",
        high, live_count, depth, reused);
    free(stack);
    free(live);
}

int main(int argc, char **argv)
{
#ifdef ISAM_PROFILE
    if (argc == 6 && strcmp(argv[5], "scale") == 0) {
        scale = true;
        argc--;
    }

#endif
    if (argc != 4 && argc != 5) {
        fprintf(stderr, "usage: %s threads operations seed [jitter]\n", argv[0]);
        return EXIT_FAILURE;
    }

    unsigned threads = number(argv[1], 1, 64);
    size_t operations = number(argv[2], threads * 8, 10000000);
#ifdef ISAM_PROFILE
    if (scale && (operations < 256 || operations % 32 != 0 ||
        threads > 32 || (threads & (threads - 1)) != 0)) {
        fprintf(stderr, "Scaling requires powers of two up to 32 and "
            "MT_OPERATIONS >= 256 divisible by 32\n");
        return EXIT_FAILURE;
    }

#endif
    uint32_t seed = number(argv[3], 0, UINT32_MAX);
    jitter_seed = seed;
    jitter_enabled = argc == 5 && number(argv[4], 0, 1) == 1;
    printf("ISAM mtstress: threads=%u operations=%zu seed=%" PRIu32 "\n",
        threads, operations, seed);
    alarm(600);
    CHECK(mkdtemp(directory) != NULL);
    char base[sizeof directory + sizeof "/data"];
    char dat[sizeof base + 4], idx[sizeof base + 4];
    snprintf(base, sizeof base, "%s/data", directory);
    snprintf(dat, sizeof dat, "%s.dat", base);
    snprintf(idx, sizeof idx, "%s.idx", base);

    struct workload w = { .threads = threads, .operations = operations,
        .high = INITIAL };
    w.order = calloc(operations, sizeof *w.order);
    struct worker *workers = calloc(threads, sizeof *workers);
    CHECK(w.order && workers);
    THREAD(pthread_barrier_init(&w.start, NULL, threads));
    struct isam_env *env = isam_env_new();
    uint64_t record[WORDS];
    struct isam_schema *schema = isam_schema_new(sizeof record, sizeof record);
    CHECK(env && schema);
    struct isam_io_ops ops = *isam_io_posix_ops();
    if (jitter_enabled) {
        ops.read_at = jitter_read;
        ops.write_at = jitter_write;
        isam_env_set_io_ops(env, &ops);
    }

    CHECK(isam_env_open(env, directory));
    CHECK(isam_file_create(env, "data", schema));
    for (size_t i = 0; i < threads; i++) {
        struct worker *p = &workers[i];
        p->work = &w;
        p->index = i;
        p->random = seed + (uint32_t)i * UINT32_C(2654435761);
        p->log = calloc((operations + threads - 1) / threads, sizeof *p->log);
        p->file = isam_file_new();
        CHECK(p->log && p->file && isam_file_open(p->file, env, "data"));
    }

    for (uint64_t id = 1; id <= INITIAL; id++) {
        uint64_t out;
        fill(record, id);
        CHECK(isam_record_insert(workers[0].file, record, sizeof record, &out));
        CHECK(out == id);
    }

    for (size_t i = 0; i < threads; i++)
        THREAD(pthread_create(&workers[i].thread, NULL, run, &workers[i]));

    for (size_t i = 0; i < threads; i++)
        THREAD(pthread_join(workers[i].thread, NULL));

#ifdef ISAM_PROFILE
    struct profile summary = {0};
#endif
    struct jitter total = {0};
    for (size_t i = 0; i < threads; i++) {
        jitter_collect(&total, &workers[i].jitter);
#ifdef ISAM_PROFILE
        profile_collect(&summary, &workers[i].profile);
#endif
        CHECK(isam_file_close(workers[i].file));
    }

    jitter_report(&total);
#ifdef ISAM_PROFILE
    CHECK(summary.item[PROFILE_READ].calls +
        summary.item[PROFILE_WRITE].calls == operations);
    CHECK(summary.item[PROFILE_SYNC].calls == 0);
    if (scale) {
        for (size_t i = HOLD_INSERT; i <= HOLD_DELETE; i++)
            CHECK(summary.item[i].calls == operations / 4);
    }

    profile_report(&summary, "mtstress");
    double seconds = (double)(summary.end - summary.start) / 1e9;
    printf("CRUD workers=%u ops/s=%.0f\n", threads,
        seconds > 0 ? (double)operations / seconds : 0);
#endif

    struct isam_check_error error = {0};
    if (!isam_check_pair(isam_io_posix_ops(), base, &error)) {
        int cause = errno;
        fprintf(stderr, "paired check: %s\n", error.reason ? error.reason : "failed");
        report(__LINE__, "isam_check_pair", cause);
    }

    CHECK(isam_file_open(workers[0].file, env, "data"));
    verify(&w, workers[0].file, dat);
    CHECK(isam_file_close(workers[0].file));
    for (size_t i = 0; i < threads; i++) {
        isam_file_free(workers[i].file);
        free(workers[i].log);
    }

    CHECK(isam_env_close(env));
    isam_env_free(env);
    isam_schema_free(schema);
    THREAD(pthread_barrier_destroy(&w.start));
    free(workers);
    free(w.order);
    CHECK(unlink(idx) == 0 && unlink(dat) == 0 && rmdir(directory) == 0);
    alarm(0);
    puts("ISAM mixed worker logs, paired check and reopen: OK");
    return EXIT_SUCCESS;
}
#endif
