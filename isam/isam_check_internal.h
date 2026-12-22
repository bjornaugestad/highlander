#ifndef ISAM_CHECK_INTERNAL_H
#define ISAM_CHECK_INTERNAL_H

#include "isam_io.h"

/* Use the supplied read-only backend; the table is borrowed. */
status_t isam_check_io(const struct isam_io_ops *ops, const char *path);

#endif
