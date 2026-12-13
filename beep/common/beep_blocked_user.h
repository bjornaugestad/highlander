#ifndef BEEP_BLOCKED_USER_H
#define BEEP_BLOCKED_USER_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct blocked_user_tag *BlockedUser;

// List results include the primary key and the complete record.
struct blocked_user_entry {
    dbid_t sub_id;
    dbid_t user_id;
    dbid_t moderator_id;
    timestamp created;
    timestamp expires;
    text_t reason;
};

BlockedUser blocked_user_new(void);
void blocked_user_free(BlockedUser p);
uint32_t blocked_user_size(void);
BlockedUser blocked_user_init(void *mem);
size_t blocked_user_size_t(BlockedUser p);

// Setters
void blocked_user_set_moderator_id(BlockedUser p, dbid_t val);
void blocked_user_set_created(BlockedUser p, timestamp val);
void blocked_user_set_expires(BlockedUser p, timestamp val);
void blocked_user_set_reason(BlockedUser p, const char *val);

// Getters
dbid_t blocked_user_moderator_id(BlockedUser p);
timestamp blocked_user_created(BlockedUser p);
timestamp blocked_user_expires(BlockedUser p);
const char *blocked_user_reason(BlockedUser p);

// Record serialization without request header or flush.
status_t blocked_user_write(BlockedUser p, connection conn);
status_t blocked_user_recv(BlockedUser p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
