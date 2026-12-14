#ifndef BEEP_DB_COMMENT_VOTE_H
#define BEEP_DB_COMMENT_VOTE_H

#include <bdb_server.h>
#include <beep_vote.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t bdb_comment_vote_set(bdb_server srv, dbid_t comment_id,
    dbid_t user_id, Vote p);
status_t bdb_comment_vote_get(bdb_server srv, dbid_t comment_id,
    dbid_t user_id, Vote p);
status_t bdb_comment_vote_delete(bdb_server srv, dbid_t comment_id,
    dbid_t user_id);
status_t bdb_comment_vote_list(bdb_server srv, bool by_comment, dbid_t id,
    dbid_t after, struct vote_entry *entries, uint32_t limit,
    uint32_t *count);

#ifdef __cplusplus
}
#endif

#endif
