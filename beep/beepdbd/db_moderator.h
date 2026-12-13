#ifndef BEEP_DB_MODERATOR_H
#define BEEP_DB_MODERATOR_H

#include <bdb_server.h>
#include <beep_moderator.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t bdb_moderator_add(bdb_server srv, dbid_t sub_id,
    dbid_t user_id, Moderator p);
status_t bdb_moderator_get(bdb_server srv, dbid_t sub_id,
    dbid_t user_id, Moderator p);
status_t bdb_moderator_delete(bdb_server srv, dbid_t sub_id,
    dbid_t user_id);
status_t bdb_moderator_list(bdb_server srv, bool by_sub, dbid_t id,
    dbid_t after, struct moderator_entry *entries,
    uint32_t limit, uint32_t *count);

status_t bdb_moderator_update_permissions(bdb_server srv, dbid_t sub_id,
    dbid_t user_id, uint32_t set, uint32_t clear);

#ifdef __cplusplus
}
#endif

#endif
