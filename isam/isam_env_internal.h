#ifndef ISAM_ENV_INTERNAL_H
#define ISAM_ENV_INTERNAL_H

#include "isam_io.h"

/* The open environment owns its path; the I/O table is borrowed. */
const char *isam_env_get_path(const struct isam_env *p);
const struct isam_io_ops *isam_env_get_io_ops(const struct isam_env *p);

/* Configuration is allowed only while closed. */
void isam_env_set_io_ops(struct isam_env *p, const struct isam_io_ops *ops);

void isam_env_file_opened(struct isam_env *p);
void isam_env_file_closed(struct isam_env *p);

#endif
