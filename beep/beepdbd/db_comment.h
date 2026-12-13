#ifndef BEEP_DB_COMMENT_H
#define BEEP_DB_COMMENT_H

#include <bdb_server.h>
#include <beep_comment.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t bdb_comment_add(bdb_server srv, Comment p);
status_t bdb_comment_get_by_id(bdb_server srv, dbid_t id, Comment p);
status_t bdb_comment_change(bdb_server srv, uint16_t request, dbid_t id,
    const char *val, timestamp modified, uint32_t set, uint32_t clear);
status_t bdb_comment_delete(bdb_server srv, dbid_t id);
status_t bdb_comment_list(bdb_server srv, uint16_t request, dbid_t owner, dbid_t after,
    Comment records, uint32_t limit, uint32_t *count);

#ifdef __cplusplus
}
#endif

#endif
