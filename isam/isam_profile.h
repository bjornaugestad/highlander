#ifndef ISAM_PROFILE_H
#define ISAM_PROFILE_H

#include <stdint.h>
#include <stdbool.h>
#include <pthread.h>

enum profile_event {
    PROFILE_READ, PROFILE_WRITE, PROFILE_STAT, PROFILE_PREAD,
    PROFILE_PWRITE, PROFILE_SYNC,
    HOLD_INSERT, HOLD_GET, HOLD_UPDATE, HOLD_DELETE, HOLD_ID,
    HOLD_CURSOR, HOLD_OPEN, PROFILE_EVENTS
};

enum { PROFILE_BINS = 66 };

struct profile_item {
    uint64_t calls;
    uint64_t ns;
    uint64_t max_ns;
    uint64_t bins[PROFILE_BINS];
};

struct profile {
    uint64_t start;
    uint64_t end;
    uint64_t worker_ns;
    struct profile_item item[PROFILE_EVENTS];
};

bool profile_configure(const char *mode);
void profile_sample(struct profile_item *p, uint64_t ns);
uint64_t profile_bound(const struct profile_item *p, unsigned permille);
void profile_operation(enum profile_event op);
int profile_lock(pthread_rwlock_t *lock, bool write);
int profile_unlock(pthread_rwlock_t *lock);
void profile_start(void);
void profile_stop(struct profile *p);
void profile_collect(struct profile *total, const struct profile *p);
void profile_report(const struct profile *p, const char *name);

#endif
