#ifndef BEEP_BDBSERVER_H
#define BEEP_BDBSERVER_H

#include <meta_common.h>

#include <beep_user.h>
#include <db_user.h>

// So for our user database, we need the following databases. Primary is always zero.
// Be precise for these are array indices!
#define DB_USER_USER           0x00   // primary db
#define DB_USER_NAME           0x01   // The secondary db
#define DB_USER_NICK           0x02   // also secondary db
#define DB_USER_EMAIL          0x03   // also secondary db
#define DB_USER_SEQUENCE       0x04   // The sequence database to generate user.id

#define DB_SUB_SUB             0x05   // Top-level sub db
#define DB_SUB_MODERATORS      0x06   // Moderators
#define DB_SUB_RULES           0x07   // rules
#define DB_SUB_BLOCKED_USERS   0x08   // Blocked users
#define DB_SUB_SUBSCRIBERS     0x09   // Who subscribes to a sub
#define DB_SUB_POST            0x0a   // Posts made to a sub
#define DB_SUB_POST_COMMENT    0x0b   // Comment to a posts made to a sub
#define DB_SUB_SEQUENCE        0x0c   // We need a sequence to generate sub.id

#define DB_SUB_NAME              0x0d
#define DB_SUB_CREATOR           0x0e
#define DB_POST_SUB              0x0f
#define DB_POST_USER             0x10
#define DB_COMMENT_POST          0x11
#define DB_COMMENT_USER          0x12
#define DB_COMMENT_PARENT        0x13
#define DB_RULE_SUB              0x14
#define DB_MODERATOR_USER        0x15
#define DB_SUBSCRIBER_USER       0x16
#define DB_BLOCKED_USER          0x17
#define DB_POST_VOTE             0x18
#define DB_POST_VOTE_USER        0x19
#define DB_COMMENT_VOTE          0x1a
#define DB_COMMENT_VOTE_USER     0x1b
#define DB_POST_SEQUENCE         0x1c
#define DB_COMMENT_SEQUENCE      0x1d
#define DB_RULE_SEQUENCE         0x1e

// Stuff we need to integrate bdb_server with meta_process
typedef struct bdb_server_tag *bdb_server;

bdb_server bdb_server_new(void);
void bdb_server_free(bdb_server p);

status_t bdb_server_do_func(void *v);
status_t bdb_server_undo_func(void *v);
status_t bdb_server_run_func(void *v);
status_t bdb_server_shutdown_func(void *v);

// The bdb server manages transactions for us
DB_TXN* bdb_server_begin(bdb_server p);
status_t bdb_server_commit(bdb_server p, DB_TXN *txn);
status_t bdb_server_rollback(bdb_server p, DB_TXN *txn);

// Assigns the id after commit; leaves u unchanged on failure.
status_t bdb_user_add(bdb_server srv, User u);
status_t bdb_user_get_by_id(bdb_server srv, dbid_t id, User u);
struct user_change;
status_t bdb_user_change(bdb_server srv, const struct user_change *c);

DB *bdb_server_get_db(bdb_server p, int id);

// Here we want the id of e.g. DB_USER_SEQUENCE, not DB_USER_USER
DB_SEQUENCE* bdb_server_get_sequence(bdb_server p, int id);

#endif

