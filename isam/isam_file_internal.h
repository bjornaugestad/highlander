#ifndef ISAM_FILE_INTERNAL_H
#define ISAM_FILE_INTERNAL_H

#include "isam.h"

struct isam_file {
    struct isam_env *env;
    struct isam_shared_file *shared;
    int dat_fd;
    int idx_fd;
    size_t record_len;
    struct isam_schema *schema;
    bool indexed;
    size_t open_cursors;
};

status_t isam_file_read_lock(const struct isam_file *p);
status_t isam_file_write_lock(const struct isam_file *p);
status_t isam_file_unlock(const struct isam_file *p, status_t result);
status_t isam_file_write_unlock(const struct isam_file *p, status_t result);

#endif
