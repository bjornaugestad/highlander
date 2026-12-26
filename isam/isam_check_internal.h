#ifndef ISAM_CHECK_INTERNAL_H
#define ISAM_CHECK_INTERNAL_H

#include "isam_io.h"

/* Use the supplied read-only backend; the table is borrowed. */
status_t isam_check_io(const struct isam_io_ops *ops, const char *path);

struct isam_check_error {
    const char *suffix;
    const char *reason;
    uint64_t page;
    uint64_t record;
};

struct isam_bitset;
struct isam_idx_header;

status_t isam_check_pages(const struct isam_io_ops *ops, int fd, int dat_fd,
    const struct isam_schema *schema,
    const struct isam_idx_header *header, uint64_t npages, uint64_t nslots,
    struct isam_bitset *records, struct isam_check_error *error);

status_t isam_check_pair(const struct isam_io_ops *ops, const char *base,
    struct isam_check_error *error);

#endif
