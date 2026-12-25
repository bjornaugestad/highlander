#include "isam_profile.h"
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <string.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Link only into profile tests and workloads. Keep hot counters
 * private to the worker and copy once before the thread exits. */
static _Thread_local struct profile local;
static _Thread_local bool running;

static _Thread_local enum profile_event operation;
static _Thread_local enum profile_event acquisition;
static _Thread_local pthread_rwlock_t *held;
static _Thread_local uint64_t requested, acquired;

/* Set before creating workers. Outside their timed intervals the
 * wrapper always calls the original fsync, even in the control. */
static enum { SYNC_FULL, SYNC_DATA, SYNC_NONE } sync_mode = SYNC_FULL;

bool profile_configure(const char *mode)
{
    assert(mode != NULL && !running);

    if (strcmp(mode, "fsync") == 0)
        sync_mode = SYNC_FULL;
    else if (strcmp(mode, "fdatasync") == 0)
        sync_mode = SYNC_DATA;
    else if (strcmp(mode, "none") == 0)
        sync_mode = SYNC_NONE;
    else
        return false;

    return true;
}

/* Upper bounds in ns: 0, 1, 2, 4, ..., 2^63 and overflow. */
void profile_sample(struct profile_item *p, uint64_t ns)
{
    assert(p != NULL);

    _Static_assert(sizeof(unsigned long long) * CHAR_BIT == 64, "64-bit clz");
    unsigned bin = ns < 2 ? (unsigned)ns :
        PROFILE_BINS - 1U - (unsigned)__builtin_clzll(ns - 1);
    p->bins[bin]++;
    p->calls++;
    p->ns += ns;
    if (ns > p->max_ns)
        p->max_ns = ns;
}

uint64_t profile_bound(const struct profile_item *p, unsigned permille)
{
    assert(p != NULL && permille > 0 && permille <= 1000);

    if (p->calls == 0)
        return 0;

    uint64_t rank = (p->calls * permille + 999) / 1000;
    for (unsigned i = 0; i < PROFILE_BINS; i++) {
        if (rank <= p->bins[i]) {
            if (i == 0)
                return 0;

            if (i == PROFILE_BINS - 1)
                return p->max_ns;

            uint64_t upper = UINT64_C(1) << (i - 1);
            return upper < p->max_ns ? upper : p->max_ns;
        }

        rank -= p->bins[i];
    }

    abort();
}


static uint64_t now(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0)
        abort();

    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

void profile_start(void)
{
    assert(!running);

    local = (struct profile){0};
    operation = PROFILE_EVENTS;
    running = true;
    local.start = now();
}

void profile_stop(struct profile *p)
{
    assert(p != NULL && running);
    assert(held == NULL);

    local.end = now();
    running = false;
    local.worker_ns = local.end - local.start;
    *p = local;
}

static void record(enum profile_event event, uint64_t start)
{
    assert(event >= PROFILE_READ && event < PROFILE_EVENTS);

    int cause = errno;
    uint64_t ns = now() - start;
    profile_sample(&local.item[event], ns);
    errno = cause;
}

void profile_collect(struct profile *total, const struct profile *p)
{
    assert(total != NULL && p != NULL && total != p);
    assert(p->start <= p->end);

    if (total->end == 0 || p->start < total->start)
        total->start = p->start;

    if (p->end > total->end)
        total->end = p->end;

    total->worker_ns += p->worker_ns;
    uint64_t remaining = p->worker_ns;
    uint64_t holds = 0, count = 0;
    for (size_t i = 0; i < PROFILE_EVENTS; i++) {
        const struct profile_item *src = &p->item[i];
        struct profile_item *dest = &total->item[i];
        if (src->max_ns > src->ns || (i < HOLD_INSERT && src->ns > remaining))
            abort();

        if (i < HOLD_INSERT)
            remaining -= src->ns;
        else {
            holds += src->ns;
            count += src->calls;
        }

        for (size_t j = 0; j < PROFILE_BINS; j++)
            dest->bins[j] += src->bins[j];

        dest->calls += src->calls;
        dest->ns += src->ns;
        if (src->max_ns > dest->max_ns)
            dest->max_ns = src->max_ns;
    }

    if (holds + p->item[PROFILE_READ].ns + p->item[PROFILE_WRITE].ns > p->worker_ns ||
        count != p->item[PROFILE_READ].calls + p->item[PROFILE_WRITE].calls)
        abort();
}

static void row(const struct profile_item *p, const char *name, double scale)
{
    assert(p != NULL && name != NULL);

    double ns = (double)p->ns;
    printf("%-12s %9" PRIu64 " %10.3f %10.3f %11.3f %8.2f",
        name, p->calls, ns / 1e6, p->calls ? ns / (double)p->calls / 1e3 : 0,
        (double)p->max_ns / 1e3, ns * scale);
    printf(" %10.3f %10.3f %10.3f %10.3f\n",
        (double)profile_bound(p, 500) / 1e3, (double)profile_bound(p, 950) / 1e3,
        (double)profile_bound(p, 990) / 1e3, (double)profile_bound(p, 999) / 1e3);
}

void profile_report(const struct profile *p, const char *name)
{
    assert(p != NULL && name != NULL && *name != '\0');
    assert(p->end >= p->start);

    static const char *const labels[] = {
        "read lock", "write lock", "fstat", "pread", "pwrite", "fsync",
        "INSERT", "GET", "UPDATE", "DELETE", "UNIQUE_ID", "CURSOR", "OPEN"
    };
    _Static_assert(sizeof labels / sizeof labels[0] == PROFILE_EVENTS,
        "missing profile label");

    if (!p->item[PROFILE_STAT].calls || !p->item[PROFILE_PREAD].calls ||
        !p->item[PROFILE_PWRITE].calls || !p->item[PROFILE_READ].calls ||
        !p->item[PROFILE_WRITE].calls)
        abort();

    double scale = p->worker_ns ? 100.0 / (double)p->worker_ns : 0;
    printf("ISAM profile %s: wall=%.3f ms workers=%.3f ms\n", name,
        (double)(p->end - p->start) / 1e6, (double)p->worker_ns / 1e6);
    puts("Percentiles are upper bounds in microseconds.");
    puts("event            calls   total ms    mean us      max us worker %"
        "        p50        p95        p99      p99.9");
    uint64_t other = p->worker_ns;
    for (size_t i = 0; i < HOLD_INSERT; i++) {
        const char *label = labels[i];
        if (i == PROFILE_SYNC && sync_mode != SYNC_FULL)
            label = sync_mode == SYNC_DATA ? "fdatasync" : "skipped sync";

        other -= p->item[i].ns;
        row(&p->item[i], label, scale);
    }

    printf("%-12s %9s %10.3f %10s %11s %8.2f\n", "other", "-",
        (double)other / 1e6, "-", "-", (double)other * scale);
    puts("Latch hold times (include nested I/O, do not add to rows above)");
    for (size_t i = HOLD_INSERT; i < PROFILE_EVENTS; i++) {
        if (p->item[i].calls)
            row(&p->item[i], labels[i], scale);
    }
}

void profile_operation(enum profile_event op)
{
    assert(op >= HOLD_INSERT && op < PROFILE_EVENTS);
    assert(held == NULL);

    operation = op;
}

int __real_pthread_rwlock_rdlock(pthread_rwlock_t *lock);
int __real_pthread_rwlock_wrlock(pthread_rwlock_t *lock);
int __real_pthread_rwlock_unlock(pthread_rwlock_t *lock);

int profile_lock(pthread_rwlock_t *lock, bool write)
{
    assert(lock != NULL && held == NULL);

    if (running)
        requested = now();

    int rc = write ? __real_pthread_rwlock_wrlock(lock) :
        __real_pthread_rwlock_rdlock(lock);
    if (running && rc == 0) {
        acquired = now();
        held = lock;
        acquisition = write ? PROFILE_WRITE : PROFILE_READ;
    }

    return rc;
}

int profile_unlock(pthread_rwlock_t *lock)
{
    assert(lock != NULL);

    if (!running)
        return __real_pthread_rwlock_unlock(lock);

    if (held != lock || operation < HOLD_INSERT || operation >= PROFILE_EVENTS)
        abort();

    uint64_t end = now();
    int rc = __real_pthread_rwlock_unlock(lock);
    held = NULL;
    profile_sample(&local.item[acquisition], acquired - requested);
    profile_sample(&local.item[operation], end - acquired);
    return rc;
}

int __real_fstat(int fd, struct stat *st);
int __wrap_fstat(int fd, struct stat *st);

int __wrap_fstat(int fd, struct stat *st)
{
    assert(fd >= 0 && st != NULL);

    if (!running)
        return __real_fstat(fd, st);

    uint64_t start = now();
    int result = __real_fstat(fd, st);
    record(PROFILE_STAT, start);
    return result;
}

ssize_t __real_pread(int fd, void *buf, size_t len, off_t offset);
ssize_t __wrap_pread(int fd, void *buf, size_t len, off_t offset);

ssize_t __wrap_pread(int fd, void *buf, size_t len, off_t offset)
{
    assert(fd >= 0 && buf != NULL && offset >= 0);

    if (!running)
        return __real_pread(fd, buf, len, offset);

    uint64_t start = now();
    ssize_t result = __real_pread(fd, buf, len, offset);
    record(PROFILE_PREAD, start);
    return result;
}

ssize_t __real_pwrite(int fd, const void *buf, size_t len, off_t offset);
ssize_t __wrap_pwrite(int fd, const void *buf, size_t len, off_t offset);

ssize_t __wrap_pwrite(int fd, const void *buf, size_t len, off_t offset)
{
    assert(fd >= 0 && buf != NULL && offset >= 0);

    if (!running)
        return __real_pwrite(fd, buf, len, offset);

    uint64_t start = now();
    ssize_t result = __real_pwrite(fd, buf, len, offset);
    record(PROFILE_PWRITE, start);
    return result;
}

int __real_fsync(int fd);
int __wrap_fsync(int fd);

int __wrap_fsync(int fd)
{
    assert(fd >= 0);

    if (!running)
        return __real_fsync(fd);

    uint64_t start = now();
    int result = 0;
    if (sync_mode == SYNC_FULL)
        result = __real_fsync(fd);
    else if (sync_mode == SYNC_DATA)
        result = fdatasync(fd);

    record(PROFILE_SYNC, start);
    return result;
}
