#ifndef BEEP_DB_BLOCKED_USER_H
#define BEEP_DB_BLOCKED_USER_H

#include <bdb_server.h>
#include <beep_blocked_user.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t bdb_blocked_user_add(bdb_server srv, dbid_t sub_id,
    dbid_t user_id, BlockedUser p);
status_t bdb_blocked_user_get(bdb_server srv, dbid_t sub_id,
    dbid_t user_id, BlockedUser p);
status_t bdb_blocked_user_delete(bdb_server srv, dbid_t sub_id,
    dbid_t user_id);
status_t bdb_blocked_user_list(bdb_server srv, bool by_sub, dbid_t id,
    dbid_t after, struct blocked_user_entry *entries,
    uint32_t limit, uint32_t *count);

status_t bdb_blocked_user_change(bdb_server srv, uint16_t request,
    dbid_t sub_id, dbid_t user_id, timestamp expires, const char *reason);

#ifdef __cplusplus
}
#endif

#endif
