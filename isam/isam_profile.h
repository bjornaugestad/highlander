#ifndef ISAM_PROFILE_H
#define ISAM_PROFILE_H

#include <stdint.h>

enum profile_event {
    PROFILE_READ, PROFILE_WRITE, PROFILE_STAT, PROFILE_PREAD,
    PROFILE_PWRITE, PROFILE_SYNC, PROFILE_EVENTS
};

struct profile_item {
    uint64_t calls;
    uint64_t ns;
    uint64_t max_ns;
};

struct profile {
    uint64_t start;
    uint64_t end;
    uint64_t worker_ns;
    struct profile_item item[PROFILE_EVENTS];
};

void profile_start(void);
void profile_stop(struct profile *p);
void profile_collect(struct profile *total, const struct profile *p);
void profile_report(const struct profile *p, const char *name);

#endif
