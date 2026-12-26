#ifndef ISAM_HANDLE_INTERNAL_H
#define ISAM_HANDLE_INTERNAL_H

#include "isam.h"

/* Separate allocation from binding for backend and lifecycle tests. */
struct isam_env *isam_env_new(void);
void isam_env_free(struct isam_env *p);
status_t isam_env_bind(struct isam_env *p, const char *path);
status_t isam_env_bind_readonly(struct isam_env *p, const char *path);
status_t isam_env_unbind(struct isam_env *p);

struct isam_file *isam_file_new(void);
void isam_file_free(struct isam_file *p);
status_t isam_file_bind(
    struct isam_file *p,
    struct isam_env *env,
    const char *name);
status_t isam_file_unbind(struct isam_file *p);

struct isam_cursor *isam_cursor_new(void);
void isam_cursor_free(struct isam_cursor *p);
status_t isam_cursor_bind(
    struct isam_cursor *p,
    struct isam_file *file,
    uint32_t index_id,
    uint32_t order);
status_t isam_cursor_unbind(struct isam_cursor *p);

#endif
