#ifndef BEEP_IGNORED_USER_H
#define BEEP_IGNORED_USER_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ignored_user_tag *IgnoredUser;

IgnoredUser ignored_user_new(void);
void ignored_user_free(IgnoredUser p);
uint32_t ignored_user_size(void);
IgnoredUser ignored_user_init(void *mem);
size_t ignored_user_size_t(IgnoredUser p);

// Setters
void ignored_user_set_created(IgnoredUser p, timestamp val);
void ignored_user_set_expires(IgnoredUser p, timestamp val);
void ignored_user_set_flags(IgnoredUser p, uint64_t val);

// Getters
timestamp ignored_user_created(IgnoredUser p);
timestamp ignored_user_expires(IgnoredUser p);
uint64_t ignored_user_flags(IgnoredUser p);

// Record serialization without request header or flush.
status_t ignored_user_write(IgnoredUser p, connection conn);
status_t ignored_user_recv(IgnoredUser p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
