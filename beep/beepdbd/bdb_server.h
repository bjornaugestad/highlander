#ifndef BEEP_BDBSERVER_H
#define BEEP_BDBSERVER_H

#include <meta_common.h>

#include <beep_user.h>
#include <db_user.h>

#ifdef __cplusplus
extern "C" {
#endif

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

// Additional entity and relationship databases.
#define DB_MODERATOR_SUB                     0x1f
#define DB_SUBSCRIBER_SUB                    0x20
#define DB_BLOCKED_SUB                       0x21
#define DB_POST_VOTE_POST                    0x22
#define DB_COMMENT_VOTE_COMMENT              0x23
#define DB_BLOCKED_MODERATOR                 0x24
#define DB_POST_MODERATION                   0x25
#define DB_POST_MODERATION_SEQUENCE          0x26
#define DB_POST_MODERATION_POST              0x27
#define DB_POST_MODERATION_MODERATOR         0x28
#define DB_POST_MODERATION_UNIQUE            0x29
#define DB_POST_METAMODERATION               0x2a
#define DB_POST_METAMODERATION_SEQUENCE      0x2b
#define DB_POST_METAMODERATION_MODERATION    0x2c
#define DB_POST_METAMODERATION_USER          0x2d
#define DB_POST_METAMODERATION_UNIQUE        0x2e
#define DB_POST_REPORT                       0x2f
#define DB_POST_REPORT_SEQUENCE              0x30
#define DB_POST_REPORT_POST                  0x31
#define DB_POST_REPORT_SUB                   0x32
#define DB_POST_REPORT_REPORTER              0x33
#define DB_POST_REPORT_RESOLVER              0x34
#define DB_SAVED_POST                        0x35
#define DB_SAVED_POST_POST                   0x36
#define DB_SAVED_POST_USER                   0x37
#define DB_COMMENT_MODERATION                0x38
#define DB_COMMENT_MODERATION_SEQUENCE       0x39
#define DB_COMMENT_MODERATION_COMMENT        0x3a
#define DB_COMMENT_MODERATION_MODERATOR      0x3b
#define DB_COMMENT_MODERATION_UNIQUE         0x3c
#define DB_COMMENT_METAMODERATION            0x3d
#define DB_COMMENT_METAMODERATION_SEQUENCE   0x3e
#define DB_COMMENT_METAMODERATION_MODERATION 0x3f
#define DB_COMMENT_METAMODERATION_USER       0x40
#define DB_COMMENT_METAMODERATION_UNIQUE     0x41
#define DB_COMMENT_REPORT                    0x42
#define DB_COMMENT_REPORT_SEQUENCE           0x43
#define DB_COMMENT_REPORT_COMMENT            0x44
#define DB_COMMENT_REPORT_SUB                0x45
#define DB_COMMENT_REPORT_REPORTER           0x46
#define DB_COMMENT_REPORT_RESOLVER           0x47
#define DB_SAVED_COMMENT                     0x48
#define DB_SAVED_COMMENT_COMMENT             0x49
#define DB_SAVED_COMMENT_USER                0x4a
#define DB_MODERATION_LOG                    0x4b
#define DB_MODERATION_LOG_SEQUENCE           0x4c
#define DB_MODERATION_LOG_MODERATOR          0x4d
#define DB_MODERATION_LOG_USER               0x4e
#define DB_MODERATION_LOG_SUB                0x4f
#define DB_MODERATION_LOG_POST               0x50
#define DB_MODERATION_LOG_COMMENT            0x51
#define DB_IGNORED_USER                      0x52
#define DB_IGNORED_USER_TARGET               0x53
#define DB_IGNORED_USER_OWNER                0x54
#define DB_MESSAGE                           0x55
#define DB_MESSAGE_SEQUENCE                  0x56
#define DB_MESSAGE_SENDER                    0x57
#define DB_MESSAGE_RECIPIENT                 0x58
#define DB_MESSAGE_PARENT                    0x59
#define DB_NOTIFICATION                      0x5a
#define DB_NOTIFICATION_SEQUENCE             0x5b
#define DB_NOTIFICATION_USER                 0x5c
#define DB_NOTIFICATION_ACTOR                0x5d
#define DB_NOTIFICATION_POST                 0x5e
#define DB_NOTIFICATION_COMMENT              0x5f
#define DB_NOTIFICATION_MESSAGE              0x60

#define DB_TAG                                   0x61
#define DB_TAG_SEQUENCE                          0x62
#define DB_TAG_NAME                              0x63
#define DB_POST_TAG                              0x64
#define DB_POST_TAG_POST                         0x65
#define DB_POST_TAG_TAG                          0x66

#define DB_MEDIA_BLOB                            0x67
#define DB_MEDIA_BLOB_SEQUENCE                   0x68
#define DB_MEDIA_BLOB_SHA256                     0x69
#define DB_MEDIA_BLOB_STATUS                     0x6a
#define DB_MEDIA                                 0x6b
#define DB_MEDIA_SEQUENCE                        0x6c
#define DB_MEDIA_BLOB_ID                         0x6d
#define DB_MEDIA_USER                            0x6e
#define DB_MEDIA_SCAN                            0x6f
#define DB_MEDIA_SCAN_SEQUENCE                   0x70
#define DB_MEDIA_SCAN_BLOB                       0x71
#define DB_MEDIA_REVIEW                          0x72
#define DB_MEDIA_REVIEW_SEQUENCE                 0x73
#define DB_MEDIA_REVIEW_BLOB                     0x74
#define DB_MEDIA_REVIEW_REVIEWER                 0x75
#define DB_POST_MEDIA                            0x76
#define DB_POST_MEDIA_POST                       0x77
#define DB_POST_MEDIA_MEDIA                      0x78
#define DB_COMMENT_MEDIA                         0x79
#define DB_COMMENT_MEDIA_COMMENT                 0x7a
#define DB_COMMENT_MEDIA_MEDIA                   0x7b

#define DB_USER_RECOMMENDER                      0x7c

// Stuff we need to integrate bdb_server with meta_process
typedef struct bdb_server_tag *bdb_server;

bdb_server bdb_server_new(void);
void bdb_server_free(bdb_server p);

status_t bdb_server_do_func(void *v);
status_t bdb_server_undo_func(void *v);
status_t bdb_server_run_func(void *v);
status_t bdb_server_shutdown_func(void *v);

// Admission covers a complete handler, including its response.
// Begin fails with ESHUTDOWN before startup or after admission closes.
// Each successful begin requires exactly one end. End returns whether
// admission remains open, so a draining callback can exit immediately.
status_t bdb_server_begin_request(bdb_server srv);
bool bdb_server_end_request(bdb_server srv);
// Close admission and wait for all admitted requests to finish.
void bdb_server_drain_requests(bdb_server srv);

// The bdb server manages transactions for us
DB_TXN* bdb_server_begin(bdb_server p);
status_t bdb_server_commit(bdb_server p, DB_TXN *txn);
status_t bdb_server_rollback(bdb_server p, DB_TXN *txn);

// Assigns the id after commit; leaves u unchanged on failure.
status_t bdb_user_add(bdb_server srv, User u);
status_t bdb_user_get_by_id(bdb_server srv, dbid_t id, User u);
status_t bdb_user_get_by_name(bdb_server srv,
    const char *val, User u);
status_t bdb_user_get_by_nick(bdb_server srv,
    const char *val, User u);
status_t bdb_user_get_by_email(bdb_server srv,
    const char *val, User u);
// recommender == 0 scans the primary DB, otherwise its secondary index.
// records is an array of limit struct user_tag objects.
status_t bdb_user_list(bdb_server srv, dbid_t recommender, dbid_t after,
    User records, uint32_t limit, uint32_t *count);
// Physical deletion; EBUSY if a restrictive foreign key remains.
status_t bdb_user_delete(bdb_server srv, dbid_t id);
struct user_change;
status_t bdb_user_change(bdb_server srv, const struct user_change *c);

DB *bdb_server_get_db(bdb_server p, int id);

// Here we want the id of e.g. DB_USER_SEQUENCE, not DB_USER_USER
DB_SEQUENCE* bdb_server_get_sequence(bdb_server p, int id);

#ifdef __cplusplus
}
#endif

#endif

