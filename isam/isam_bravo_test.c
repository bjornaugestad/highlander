#include "isam_check_internal.h"
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef CHECK_ISAM

enum { READERS = 4, SLOTS = 1021 };
struct row {
    uint64_t words[33];
};

static const struct isam_table_spec table = {
    .name = "bravo", .min_len = sizeof(struct row), .max_len = sizeof(struct row)
};

static char directory[] = "./isam-bravo-XXXXXX";
static struct isam_env *env;
static pthread_barrier_t gate;
static size_t rounds;
static _Thread_local size_t step;
static unsigned seed;
static uint64_t version[SLOTS + 1];

static void report(int line, const char *expr, int cause)
{
    fprintf(stderr, "Castle Bravo:%d: %s: %s (%s, seed=%u round=%zu)\n",
        line, expr, cause ? strerror(cause) : "mismatch", directory, seed, step);
    exit(EXIT_FAILURE);
}

#define CHECK(expr) do { if (!(expr)) report(__LINE__, #expr, errno); } while (0)
#define THREAD(expr) do { int rc_ = (expr); \
    if (rc_) report(__LINE__, #expr, rc_); } while (0)

static void meet(void)
{
    int rc = pthread_barrier_wait(&gate);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

static struct row payload(size_t slot, uint64_t generation)
{
    assert(slot > 0 && slot <= SLOTS && generation > 0);

    struct row row;
    for (size_t i = 0; i < sizeof row.words / sizeof row.words[0]; i++)
        row.words[i] = (generation * 65536 + slot) * (2 * i + 1);

    return row;
}

struct answer {
    size_t slot;
    uint64_t generation;
    int error;
};

struct reader {
    size_t anchor;
    bool pending;
    bool start;
    enum isam_mode mode;
    struct answer before;
    struct row row;
    uint64_t slot;
    int error;
};

static void *read_rows(void *arg)
{
    assert(arg != NULL);

    struct reader *p = arg;
    struct isam_file *file = isam_file_open(env, table.name);
    CHECK(file);
    struct isam_cursor *cursor = isam_cursor_open(file, ISAM_INDEX_PHYSICAL);
    CHECK(cursor);
    for (size_t i = 0; i < rounds; i++) {
        step = i;
        meet();
        p->slot = UINT64_MAX;
        memset(&p->row, 0, sizeof p->row);
        errno = 0;
        status_t ok = p->start ? isam_cursor_start(cursor, NULL, 0, p->mode)
            : isam_cursor_read(cursor, &p->row, &p->slot, p->mode);
        p->error = ok ? 0 : errno;
        CHECK(ok || p->error != 0);
        meet();
    }

    CHECK(isam_cursor_close(cursor));
    CHECK(isam_file_close(file));
    return NULL;
}

/* Select the smallest or largest eligible live ID in the model. */
static struct answer expected(const struct reader *p)
{
    assert(p != NULL && p->anchor <= SLOTS);

    size_t lo = 1, hi = SLOTS;
    if (p->mode != ISAM_FIRST && p->mode != ISAM_LAST) {
        if (!p->anchor)
            return (struct answer){ .error = ENODATA };

        if (p->mode == ISAM_CURR)
            lo = hi = p->anchor;
        else if (p->mode == ISAM_NEXT)
            lo = p->anchor + !p->pending;
        else
            hi = p->anchor - !p->pending;
    }

    size_t hit = 0;
    for (size_t i = lo; i <= hi; i++) {
        if (version[i]) {
            hit = i;
            if (p->mode == ISAM_FIRST || p->mode == ISAM_NEXT)
                break;
        }
    }

    return (struct answer){ hit, version[hit], hit ? 0 : ENOENT };
}

static bool matches(const struct reader *p, struct answer a)
{
    assert(p != NULL);

    if (p->error != a.error)
        return false;

    if (a.error || p->start)
        return p->slot == UINT64_MAX;

    struct row row = payload(a.slot, a.generation);
    return p->slot == a.slot && !memcmp(&p->row, &row, sizeof row);
}

static void verify(struct reader *p, size_t worker)
{
    assert(p != NULL && worker < READERS);

    struct answer a = p->before, b = expected(p);
    if (!matches(p, a) && !matches(p, b)) {
        fprintf(stderr, "reader=%zu anchor=%zu pending=%d start=%d mode=%d "
            "expected slot/version/error %zu/%" PRIu64 "/%d or %zu/%" PRIu64
            "/%d, got slot=%" PRIu64 " error=%d\n", worker, p->anchor,
            p->pending, p->start, p->mode, a.slot, a.generation, a.error,
            b.slot, b.generation, b.error, p->slot, p->error);
        report(__LINE__, "cursor result", 0);
    }

    if (p->error && p->mode == ISAM_CURR)
        return;

    p->anchor = p->error ? 0 : p->start ? a.slot : p->slot;
    p->pending = p->start && !p->error;
}

/* 509 and 1021 are coprime. Reverse the permutation on refill. */
static void mutate(struct isam_file *file, size_t operation, size_t target)
{
    assert(file != NULL && target <= SLOTS);

    size_t phase = target ? 2 : operation / SLOTS % 3;
    size_t i = operation % SLOTS;
    if (phase == 1)
        i = SLOTS - 1 - i;

    size_t slot = target ? target : 1 + (509 * i + seed % SLOTS) % SLOTS;
    if (phase == 0) {
        CHECK(isam_record_delete(file, slot));
        version[slot] = 0;
        return;
    }

    struct row row = payload(slot, step + 2);
    if (phase == 1) {
        uint64_t id;
        CHECK(isam_record_insert(file, &row, &id));
        CHECK(id == slot);
    } else {
        CHECK(isam_record_update(file, slot, &row));
    }

    version[slot] = step + 2;
}

static void race(struct isam_file *file)
{
    assert(file != NULL);

    struct reader readers[READERS] = {0};
    pthread_t threads[READERS];
    THREAD(pthread_barrier_init(&gate, NULL, READERS + 1));
    for (size_t i = 0; i < READERS; i++)
        THREAD(pthread_create(&threads[i], NULL, read_rows, &readers[i]));

    uint32_t state = seed;
    size_t operation = 0;
    for (step = 0; step < rounds; step++) {
        if (step % 1024 == 0)
            alarm(120);

        bool start = step % 11 == 0;
        for (size_t i = 0; i < READERS; i++) {
            static const enum isam_mode modes[] = {
                ISAM_FIRST, ISAM_LAST, ISAM_CURR, ISAM_CURR,
                ISAM_NEXT, ISAM_PREV, ISAM_NEXT, ISAM_PREV
            };
            struct reader *p = &readers[i];
            state = state * 1664525u + 1013904223u;
            p->start = start;
            p->mode = modes[(state >> 29) % (start ? 2u : 8u)];
            p->before = expected(p);
        }

        meet();
        if (!start) {
            /* Regularly race an update of the exact row about to be read. */
            size_t target = step % 5 == 1 ? readers[0].before.slot : 0;
            mutate(file, operation, target);
            if (!target)
                operation++;
        }

        meet();
        for (size_t i = 0; i < READERS; i++)
            verify(&readers[i], i);
    }

    for (size_t i = 0; i < READERS; i++)
        THREAD(pthread_join(threads[i], NULL));

    THREAD(pthread_barrier_destroy(&gate));
    alarm(0);
}

static void scan(struct isam_cursor *cursor, bool reverse)
{
    assert(cursor != NULL);

    enum isam_mode mode = reverse ? ISAM_LAST : ISAM_FIRST;
    uint64_t id;
    struct row row;
    for (size_t i = 0; i < SLOTS; i++) {
        size_t slot = reverse ? SLOTS - i : i + 1;
        if (!version[slot])
            continue;

        struct row want = payload(slot, version[slot]);
        CHECK(isam_cursor_read(cursor, &row, &id, mode));
        CHECK(id == slot && !memcmp(&row, &want, sizeof row));
        mode = reverse ? ISAM_PREV : ISAM_NEXT;
    }

    CHECK(!isam_cursor_read(cursor, &row, NULL, mode) && errno == ENOENT);
}

static unsigned number(const char *s)
{
    assert(s != NULL);

    char *end;
    errno = 0;
    unsigned long n = strtoul(s, &end, 10);
    if (*s < '0' || *s > '9' || *end || errno || n > UINT32_MAX)
        report(__LINE__, "expected unsigned 32-bit decimal", EINVAL);

    return (unsigned)n;
}

int main(int argc, char **argv)
{
    CHECK(argc == 3);
    rounds = number(argv[1]);
    seed = number(argv[2]);
    if (!rounds)
        report(__LINE__, "BRAVO_ROUNDS must be positive", EINVAL);

    CHECK(mkdtemp(directory));
    env = isam_env_open(directory);
    CHECK(env);
    struct isam_file *file = isam_file_build_from_spec(env, &table);
    CHECK(file);
    for (size_t i = 1; i <= SLOTS; i++) {
        uint64_t id;
        version[i] = 1;
        struct row row = payload(i, 1);
        CHECK(isam_record_insert(file, &row, &id));
        CHECK(id == i);
    }

    race(file);
    CHECK(isam_file_close(file));
    char path[128];
    int n = snprintf(path, sizeof path, "%s/%s", directory, table.name);
    CHECK(n > 0 && (size_t)n + sizeof ".dat" <= sizeof path);
    struct isam_check_error error;
    CHECK(isam_check_pair(isam_io_posix_ops(), path, &error));
    file = isam_file_open(env, table.name);
    CHECK(file);
    struct isam_cursor *cursor = isam_cursor_open(file, ISAM_INDEX_PHYSICAL);
    CHECK(cursor);
    scan(cursor, false);
    scan(cursor, true);
    CHECK(isam_cursor_close(cursor));
    CHECK(isam_file_close(file));
    CHECK(isam_env_close(env));
    strcpy(path + n, ".dat");
    CHECK(unlink(path) == 0);
    strcpy(path + n, ".idx");
    CHECK(unlink(path) == 0);
    CHECK(rmdir(directory) == 0);
    return EXIT_SUCCESS;
}
#endif
