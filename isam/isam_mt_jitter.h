#ifndef ISAM_MT_JITTER_H
#define ISAM_MT_JITTER_H

#include "isam_io.h"
#include <inttypes.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/* Private to the two single-source stress tests. Only mixed
 * workers opt in. Setup, controlled schedules and replay stay out. */
struct jitter_stream {
    uint32_t state;
    size_t yields;
    size_t sleeps;
};

struct jitter {
    struct jitter_stream calls;
    struct jitter_stream io;
};

static bool jitter_enabled;
static uint32_t jitter_seed;
static _Thread_local struct jitter *local_jitter;

static uint32_t number(const char *s, uint32_t low, uint32_t high)
{
    assert(s != NULL && low <= high);

    char *end;
    errno = 0;
    unsigned long value = strtoul(s, &end, 10);
    if (*s < '0' || *s > '9' || *end || errno || value < low || value > high) {
        fprintf(stderr, "Expected %" PRIu32 "..%" PRIu32 ", got '%s'\n",
            low, high, s);
        exit(EXIT_FAILURE);
    }

    return (uint32_t)value;
}

static void jitter_start(struct jitter *p, size_t index)
{
    assert(p != NULL && index <= UINT32_MAX);
    assert(local_jitter == NULL);

    if (!jitter_enabled)
        return;

    /* Keep both streams independent of the workload generator. */
    p->calls.state = (jitter_seed ^ UINT32_C(0x85ebca6b)) +
        (uint32_t)index * UINT32_C(0x9e3779b9);
    p->io.state = p->calls.state ^ UINT32_C(0xc2b2ae35);
    local_jitter = p;
}

static void jitter_delay(struct jitter_stream *p)
{
    assert(p != NULL);

    p->state = p->state * UINT32_C(1664525) + UINT32_C(1013904223);
    uint32_t choice = p->state >> 24;
    if (choice >= 8)
        return;

    int saved = errno;
    if (choice == 0) {
        struct timespec delay = { .tv_nsec = 1000L * (1 + p->state % 50) };
        while (nanosleep(&delay, &delay) != 0) {
            if (errno != EINTR) {
                perror("nanosleep");
                exit(EXIT_FAILURE);
            }
        }

        p->sleeps++;
    } else {
        if (sched_yield() != 0) {
            perror("sched_yield");
            exit(EXIT_FAILURE);
        }

        p->yields++;
    }

    errno = saved;
}

static void jitter_call(void)
{
    if (local_jitter != NULL)
        jitter_delay(&local_jitter->calls);
}

static status_t jitter_read(void *context, int fd, off_t offset,
    void *dest, size_t len, size_t *received)
{
    assert(context == NULL && fd >= 0 && offset >= 0);
    assert(dest != NULL && len > 0 && received != NULL);

    if (local_jitter != NULL)
        jitter_delay(&local_jitter->io);

    return isam_io_posix_ops()->read_at(context, fd, offset, dest, len, received);
}

static status_t jitter_write(void *context, int fd, off_t offset,
    const void *src, size_t len, size_t *written)
{
    assert(context == NULL && fd >= 0 && offset >= 0);
    assert(src != NULL && len > 0 && written != NULL);

    if (local_jitter != NULL)
        jitter_delay(&local_jitter->io);

    return isam_io_posix_ops()->write_at(context, fd, offset, src, len, written);
}

/* Only the main thread collects counters after join. */
static void jitter_collect(struct jitter *total, const struct jitter *p)
{
    assert(total != NULL && p != NULL && total != p);

    total->calls.yields += p->calls.yields;
    total->calls.sleeps += p->calls.sleeps;
    total->io.yields += p->io.yields;
    total->io.sleeps += p->io.sleeps;
}

static void jitter_report(const struct jitter *p)
{
    assert(p != NULL);

    if (!jitter_enabled)
        return;

    printf("ISAM jitter: seed=%" PRIu32 " calls=%zu/%zu io=%zu/%zu (yields/sleeps)\n",
        jitter_seed, p->calls.yields, p->calls.sleeps, p->io.yields, p->io.sleeps);
}
#endif
