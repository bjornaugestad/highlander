#ifndef ISAM_ENV_INTERNAL_H
#define ISAM_ENV_INTERNAL_H

#include "isam_io.h"
#include <pthread.h>

void isam_env_clear_error(const struct isam_env *p);
status_t isam_env_result(struct isam_env *p, status_t result);

/* The open environment owns its path; the I/O table is borrowed. */
const char *isam_env_get_path(const struct isam_env *p);
const struct isam_io_ops *isam_env_get_io_ops(const struct isam_env *p);

/* Configuration is allowed only while closed. */
void isam_env_set_io_ops(struct isam_env *p, const struct isam_io_ops *ops);

/* The environment mutex protects the list and reference counts.
 * Each open or validating handle holds a reference to the pair. */
struct isam_shared_file {
    struct isam_io_identity dat;
    struct isam_io_identity idx;
    struct isam_shared_file *next;
    int dat_guard;
    int idx_guard;
    size_t references;
    pthread_rwlock_t latch;
    /* Protected by latch. Equal bounds mean no unused IDs. */
    uint64_t last_issued;
    uint64_t last_reserved;
    bool failed; /* Protected by latch until the last detach. */
};

/* Local Linux ownership, also used by the offline checker. */
status_t isam_lock_fd(int fd, bool readonly);

struct isam_shared_file *isam_env_attach(struct isam_env *p,
    int dat_fd, int idx_fd);
/* Optional failed component is written only on guard close error. */
status_t isam_env_detach(struct isam_env *p, struct isam_shared_file *shared,
    enum isam_component *failed);

#endif
