#include "isam_profile.h"
#include "isam_file_internal.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Link only into the two profile executables. Keep hot counters
 * private to the worker and copy once before the thread exits. */
static _Thread_local struct profile local;
static _Thread_local bool running;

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
    running = true;
    local.start = now();
}

void profile_stop(struct profile *p)
{
    assert(p != NULL && running);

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
    struct profile_item *item = &local.item[event];
    item->calls++;
    item->ns += ns;
    if (ns > item->max_ns)
        item->max_ns = ns;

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
    for (size_t i = 0; i < PROFILE_EVENTS; i++) {
        const struct profile_item *src = &p->item[i];
        struct profile_item *dest = &total->item[i];
        if (src->max_ns > src->ns || src->ns > remaining)
            abort();

        remaining -= src->ns;
        dest->calls += src->calls;
        dest->ns += src->ns;
        if (src->max_ns > dest->max_ns)
            dest->max_ns = src->max_ns;
    }
}

void profile_report(const struct profile *p, const char *name)
{
    assert(p != NULL && name != NULL && *name != '\0');
    assert(p->end >= p->start);

    static const char *const labels[] = {
        "read lock", "write lock", "fstat", "pread", "pwrite", "fsync"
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
    puts("event            calls     total ms     mean us      max us   worker %");
    uint64_t other = p->worker_ns;
    for (size_t i = 0; i < PROFILE_EVENTS; i++) {
        const struct profile_item *item = &p->item[i];
        double ns = (double)item->ns;
        other -= item->ns;
        printf("%-11s %10" PRIu64 " %12.3f %11.3f %11.3f %10.2f\n",
            labels[i], item->calls, ns / 1e6,
            item->calls ? ns / (double)item->calls / 1e3 : 0,
            (double)item->max_ns / 1e3, ns * scale);
    }

    printf("%-11s %10s %12.3f %11s %11s %10.2f\n", "other", "-",
        (double)other / 1e6, "-", "-", (double)other * scale);
}

status_t __real_isam_file_read_lock(const struct isam_file *p);
status_t __wrap_isam_file_read_lock(const struct isam_file *p);

status_t __wrap_isam_file_read_lock(const struct isam_file *p)
{
    assert(p != NULL);

    if (!running)
        return __real_isam_file_read_lock(p);

    uint64_t start = now();
    status_t result = __real_isam_file_read_lock(p);
    record(PROFILE_READ, start);
    return result;
}

status_t __real_isam_file_write_lock(const struct isam_file *p);
status_t __wrap_isam_file_write_lock(const struct isam_file *p);

status_t __wrap_isam_file_write_lock(const struct isam_file *p)
{
    assert(p != NULL);

    if (!running)
        return __real_isam_file_write_lock(p);

    uint64_t start = now();
    status_t result = __real_isam_file_write_lock(p);
    record(PROFILE_WRITE, start);
    return result;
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
    int result = __real_fsync(fd);
    record(PROFILE_SYNC, start);
    return result;
}
