#ifndef BEEP_DB_POST_H
#define BEEP_DB_POST_H

#include <bdb_server.h>
#include <beep_post.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t bdb_post_add(bdb_server srv, Post p);
status_t bdb_post_get_by_id(bdb_server srv, dbid_t id, Post p);
status_t bdb_post_change(bdb_server srv, uint16_t request, dbid_t id,
    const char *val, timestamp modified, uint32_t set, uint32_t clear);
status_t bdb_post_delete(bdb_server srv, dbid_t id);
status_t bdb_post_list(bdb_server srv, bool by_sub, dbid_t owner, dbid_t after,
    Post records, uint32_t limit, uint32_t *count);

#ifdef __cplusplus
}
#endif

#endif
