#ifndef BEEP_DB_SUBSCRIBER_H
#define BEEP_DB_SUBSCRIBER_H

#include <bdb_server.h>
#include <beep_subscriber.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t bdb_subscriber_add(bdb_server srv, dbid_t sub_id,
    dbid_t user_id, Subscriber p);
status_t bdb_subscriber_get(bdb_server srv, dbid_t sub_id,
    dbid_t user_id, Subscriber p);
status_t bdb_subscriber_delete(bdb_server srv, dbid_t sub_id,
    dbid_t user_id);
status_t bdb_subscriber_list(bdb_server srv, bool by_sub, dbid_t id,
    dbid_t after, struct subscriber_entry *entries,
    uint32_t limit, uint32_t *count);

#ifdef __cplusplus
}
#endif

#endif
