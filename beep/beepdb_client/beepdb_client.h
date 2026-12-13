#ifndef BEEPDB_CLIENT_H
#define BEEPDB_CLIENT_H

#include <beep_user.h>

#ifdef __cplusplus
extern "C" {
#endif

// On success, assigns a positive id to u and preserves errno.
// On failure, sets errno and leaves u unchanged.
// The caller supplies created.
// The caller owns conn and must discard it on failure; a failed
// exchange does not imply that the server rolled back the operation.
status_t user_add(connection conn, User u);

// Read and update operations preserve errno on success. On failure,
// errno is set; discard the connection as for user_add().
// Get leaves u unchanged on failure. Updates change only the named
// fields. No implicit timestamps or changes to derived counters.
status_t user_get_by_id(connection conn, dbid_t id, User u);
status_t user_get_by_name(connection conn,
    const char *val, User u);
status_t user_get_by_nick(connection conn,
    const char *val, User u);
status_t user_get_by_email(connection conn,
    const char *val, User u);
// Physical deletion; EBUSY if a restrictive foreign key remains.
status_t user_delete(connection conn, dbid_t id);
status_t user_update_name(connection conn, dbid_t id,
    const char *val);
status_t user_update_nick(connection conn, dbid_t id,
    const char *val);
status_t user_update_email(connection conn, dbid_t id,
    const char *val);
status_t user_update_deleted(connection conn,
    dbid_t id, timestamp val);
status_t user_update_cannot_log_in_until(connection conn,
    dbid_t id, timestamp val);
status_t user_update_cannot_post_until(connection conn,
    dbid_t id, timestamp val);
status_t user_update_cannot_moderate_until(connection conn,
    dbid_t id, timestamp val);
status_t user_update_cannot_metamoderate_until(connection conn,
    dbid_t id, timestamp val);
status_t user_update_cannot_recommend_until(connection conn,
    dbid_t id, timestamp val);
status_t user_update_ghosted_until(connection conn,
    dbid_t id, timestamp val);
// Set and clear disjoint bits without replacing the flags word.
status_t user_update_flags(connection conn, dbid_t id,
    uint64_t set, uint64_t clear);
// Replace a moderation allowance and its expiry in one transaction.
status_t user_grant_modpoints(connection conn, dbid_t id,
    uint32_t points, timestamp expires);

#ifdef __cplusplus
}
#endif

#endif
