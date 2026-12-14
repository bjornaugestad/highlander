#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <stdatomic.h>
#include <pthread.h>
#include <db.h>

#include <meta_common.h>

#include <bdb_server.h>
#include <db_user.h>
#include <beep_db.h>

struct bdb_server_tag {
    DB_ENV *envp; 
    const char *homedir;
    pthread_t checkpoint_tid;
    _Atomic bool shutting_down;

    // Protect admission and the count with the same mutex.
    pthread_mutex_t request_lock;
    pthread_cond_t requests_drained;
    bool accepting_requests;
    size_t pending_requests;

    // Some stats
    _Atomic size_t ncommits, ncommit_failures;
    _Atomic size_t nrollbacks, nrollback_failures;
};

// A synchronization failure makes it unsafe to continue or close BDB.
static void request_sync(int err)
{
    if (err != 0) {
        fprintf(stderr, "request synchronization: %s\n", strerror(err));
        abort();
    }
}

status_t bdb_server_begin_request(bdb_server srv)
{
    assert(srv != NULL);
    request_sync(pthread_mutex_lock(&srv->request_lock));
    bool accepting = srv->accepting_requests;
    if (accepting)
        srv->pending_requests++;
    request_sync(pthread_mutex_unlock(&srv->request_lock));
    return accepting ? success : fail(ESHUTDOWN);
}

bool bdb_server_end_request(bdb_server srv)
{
    assert(srv != NULL);
    request_sync(pthread_mutex_lock(&srv->request_lock));
    assert(srv->pending_requests > 0);
    srv->pending_requests--;
    bool accepting = srv->accepting_requests;
    if (!accepting && srv->pending_requests == 0)
        request_sync(pthread_cond_broadcast(&srv->requests_drained));
    request_sync(pthread_mutex_unlock(&srv->request_lock));
    return accepting;
}

void bdb_server_drain_requests(bdb_server srv)
{
    assert(srv != NULL);
    request_sync(pthread_mutex_lock(&srv->request_lock));
    srv->accepting_requests = false;
    while (srv->pending_requests != 0)
        request_sync(pthread_cond_wait(&srv->requests_drained,
            &srv->request_lock));
    request_sync(pthread_mutex_unlock(&srv->request_lock));
}

// Lots of databases. One primary, dbp, three secondary ones for unique constraints,
// and finally a place for the user sequence to be stored.
// 20251202: We need a unified way of dealing with databases, as there will be lots of them.
// So we're back to the good old database struct and will add functions do deal with them.
// 20251204: Since we must open all or nothing when starting, we merge all db_create/open/
// db_sequence_create, accociate. So no longer per database, now we go per *server*.
struct database {
    int id;
    DB *dbp; 
    void *txp;                   // Transaction pointer
    const char *diskfile; 
    const char *logical_db_name; // Optional
    DBTYPE access;     // BTREE/QUEUE/HASH
    uint32_t set_flags;
    uint32_t open_flags;
    int mode; // File's mode on disk (think umask)
};

#define DEFAULT_SET_FLAGS  (0)
#define DEFAULT_OPEN_FLAGS (DB_AUTO_COMMIT | DB_CREATE | DB_THREAD)
#define DEFAULT_MODE_FLAGS (0600)

static struct database databases[] = {
    // user
    { DB_USER_USER,     NULL, NULL, "users.db",          NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_USER_NAME,     NULL, NULL, "users_name.db",     NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_USER_NICK,     NULL, NULL, "users_nick.db",     NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_USER_EMAIL,    NULL, NULL, "users_email.db",    NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_USER_SEQUENCE, NULL, NULL, "users_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },

    // sub(reddits)
    { DB_SUB_SUB,           NULL, NULL, "subs.db",           NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_MODERATORS,    NULL, NULL, "sub_moderators.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_RULES,         NULL, NULL, "sub_rules.db",      NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_BLOCKED_USERS, NULL, NULL, "blocked_users.db",  NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_SUBSCRIBERS,   NULL, NULL, "subscribers.db",    NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_POST,          NULL, NULL, "sub_posts.db",      NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_POST_COMMENT,  NULL, NULL, "sub_comments.db",   NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_SEQUENCE,      NULL, NULL, "subs_sequence.db",  NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },

    // Secondary indexes and additional primary databases.
    { DB_SUB_NAME,             NULL, NULL, "subs_name.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_CREATOR,          NULL, NULL, "subs_creator.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_SUB,             NULL, NULL, "posts_sub.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_USER,            NULL, NULL, "posts_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_POST,         NULL, NULL, "comments_post.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_USER,         NULL, NULL, "comments_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_PARENT,       NULL, NULL, "comments_parent.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_RULE_SUB,             NULL, NULL, "rules_sub.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MODERATOR_USER,       NULL, NULL, "moderators_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUBSCRIBER_USER,      NULL, NULL, "subscribers_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_BLOCKED_USER,         NULL, NULL, "blocked_users_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_VOTE,            NULL, NULL, "post_votes.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_VOTE_USER,       NULL, NULL, "post_votes_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_VOTE,         NULL, NULL, "comment_votes.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_VOTE_USER,    NULL, NULL, "comment_votes_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_SEQUENCE,        NULL, NULL, "posts_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_SEQUENCE,     NULL, NULL, "comments_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_RULE_SEQUENCE,        NULL, NULL, "rules_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },

    // Moderation, reporting, messaging and relationship indexes.
    { DB_MODERATOR_SUB, NULL, NULL, "moderators_sub.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUBSCRIBER_SUB, NULL, NULL, "subscribers_sub.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_BLOCKED_SUB, NULL, NULL, "blocked_users_sub.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_VOTE_POST, NULL, NULL, "post_votes_post.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_VOTE_COMMENT, NULL, NULL, "comment_votes_comment.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_BLOCKED_MODERATOR, NULL, NULL, "blocked_users_moderator.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_MODERATION, NULL, NULL, "post_moderations.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_MODERATION_SEQUENCE, NULL, NULL, "post_moderations_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_MODERATION_POST, NULL, NULL, "post_moderations_post.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_MODERATION_MODERATOR, NULL, NULL, "post_moderations_moderator.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_MODERATION_UNIQUE, NULL, NULL, "post_moderations_unique.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_METAMODERATION, NULL, NULL, "post_metamoderations.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_METAMODERATION_SEQUENCE, NULL, NULL, "post_metamoderations_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_METAMODERATION_MODERATION, NULL, NULL, "post_metamoderations_moderation.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_METAMODERATION_USER, NULL, NULL, "post_metamoderations_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_METAMODERATION_UNIQUE, NULL, NULL, "post_metamoderations_unique.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_REPORT, NULL, NULL, "post_reports.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_REPORT_SEQUENCE, NULL, NULL, "post_reports_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_REPORT_POST, NULL, NULL, "post_reports_post.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_REPORT_SUB, NULL, NULL, "post_reports_sub.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_REPORT_REPORTER, NULL, NULL, "post_reports_reporter.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_REPORT_RESOLVER, NULL, NULL, "post_reports_resolver.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SAVED_POST, NULL, NULL, "saved_posts.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SAVED_POST_POST, NULL, NULL, "saved_posts_post.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SAVED_POST_USER, NULL, NULL, "saved_posts_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_MODERATION, NULL, NULL, "comment_moderations.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_MODERATION_SEQUENCE, NULL, NULL, "comment_moderations_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_MODERATION_COMMENT, NULL, NULL, "comment_moderations_comment.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_MODERATION_MODERATOR, NULL, NULL, "comment_moderations_moderator.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_MODERATION_UNIQUE, NULL, NULL, "comment_moderations_unique.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_METAMODERATION, NULL, NULL, "comment_metamoderations.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_METAMODERATION_SEQUENCE, NULL, NULL, "comment_metamoderations_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_METAMODERATION_MODERATION, NULL, NULL, "comment_metamoderations_moderation.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_METAMODERATION_USER, NULL, NULL, "comment_metamoderations_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_METAMODERATION_UNIQUE, NULL, NULL, "comment_metamoderations_unique.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_REPORT, NULL, NULL, "comment_reports.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_REPORT_SEQUENCE, NULL, NULL, "comment_reports_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_REPORT_COMMENT, NULL, NULL, "comment_reports_comment.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_REPORT_SUB, NULL, NULL, "comment_reports_sub.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_REPORT_REPORTER, NULL, NULL, "comment_reports_reporter.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_REPORT_RESOLVER, NULL, NULL, "comment_reports_resolver.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SAVED_COMMENT, NULL, NULL, "saved_comments.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SAVED_COMMENT_COMMENT, NULL, NULL, "saved_comments_comment.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SAVED_COMMENT_USER, NULL, NULL, "saved_comments_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MODERATION_LOG, NULL, NULL, "moderation_log.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MODERATION_LOG_SEQUENCE, NULL, NULL, "moderation_log_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MODERATION_LOG_MODERATOR, NULL, NULL, "moderation_log_moderator.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MODERATION_LOG_USER, NULL, NULL, "moderation_log_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MODERATION_LOG_SUB, NULL, NULL, "moderation_log_sub.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MODERATION_LOG_POST, NULL, NULL, "moderation_log_post.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MODERATION_LOG_COMMENT, NULL, NULL, "moderation_log_comment.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_IGNORED_USER, NULL, NULL, "ignored_users.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_IGNORED_USER_TARGET, NULL, NULL, "ignored_users_target.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_IGNORED_USER_OWNER, NULL, NULL, "ignored_users_owner.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MESSAGE, NULL, NULL, "messages.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MESSAGE_SEQUENCE, NULL, NULL, "messages_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MESSAGE_SENDER, NULL, NULL, "messages_sender.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MESSAGE_RECIPIENT, NULL, NULL, "messages_recipient.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MESSAGE_PARENT, NULL, NULL, "messages_parent.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_NOTIFICATION, NULL, NULL, "notifications.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_NOTIFICATION_SEQUENCE, NULL, NULL, "notifications_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_NOTIFICATION_USER, NULL, NULL, "notifications_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_NOTIFICATION_ACTOR, NULL, NULL, "notifications_actor.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_NOTIFICATION_POST, NULL, NULL, "notifications_post.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_NOTIFICATION_COMMENT, NULL, NULL, "notifications_comment.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_NOTIFICATION_MESSAGE, NULL, NULL, "notifications_message.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_TAG, NULL, NULL, "tags.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_TAG_SEQUENCE, NULL, NULL, "tags_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_TAG_NAME, NULL, NULL, "tags_name.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_TAG, NULL, NULL, "post_tags.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_TAG_POST, NULL, NULL, "post_tags_post.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_TAG_TAG, NULL, NULL, "post_tags_tag.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_BLOB, NULL, NULL, "media_blobs.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_BLOB_SEQUENCE, NULL, NULL, "media_blobs_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_BLOB_SHA256, NULL, NULL, "media_blobs_sha256.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_BLOB_STATUS, NULL, NULL, "media_blobs_status.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA, NULL, NULL, "media.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_SEQUENCE, NULL, NULL, "media_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_BLOB_ID, NULL, NULL, "media_blob_id.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_USER, NULL, NULL, "media_user.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_SCAN, NULL, NULL, "media_scans.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_SCAN_SEQUENCE, NULL, NULL, "media_scans_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_SCAN_BLOB, NULL, NULL, "media_scans_blob.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_REVIEW, NULL, NULL, "media_reviews.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_REVIEW_SEQUENCE, NULL, NULL, "media_reviews_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_REVIEW_BLOB, NULL, NULL, "media_reviews_blob.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MEDIA_REVIEW_REVIEWER, NULL, NULL, "media_reviews_reviewer.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_MEDIA, NULL, NULL, "post_media.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_MEDIA_POST, NULL, NULL, "post_media_post.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_MEDIA_MEDIA, NULL, NULL, "post_media_media.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_MEDIA, NULL, NULL, "comment_media.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_MEDIA_COMMENT, NULL, NULL, "comment_media_comment.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_MEDIA_MEDIA, NULL, NULL, "comment_media_media.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_USER_RECOMMENDER, NULL, NULL, "users_recommender.db", NULL, DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
};

static struct sequence {
    int dbid, seqid;
    DB_SEQUENCE *seq;
    DBT key;
    char name[50];
    db_seq_t initial_value;
} sequences[] = {
    { DB_USER_USER, DB_USER_SEQUENCE, NULL, {0, }, "user_sequence", 1},
    { DB_SUB_SUB,   DB_SUB_SEQUENCE,  NULL, {0, }, "subs_sequence", 1},
    { DB_SUB_POST, DB_POST_SEQUENCE, NULL, {0, }, "post_sequence", 1},
    { DB_SUB_POST_COMMENT, DB_COMMENT_SEQUENCE, NULL, {0, }, "comment_sequence", 1},
    { DB_SUB_RULES, DB_RULE_SEQUENCE, NULL, {0, }, "rule_sequence", 1},
    { DB_POST_MODERATION, DB_POST_MODERATION_SEQUENCE, NULL, {0, }, "post_moderations_sequence", 1},
    { DB_POST_METAMODERATION, DB_POST_METAMODERATION_SEQUENCE, NULL, {0, }, "post_metamoderations_sequence", 1},
    { DB_POST_REPORT, DB_POST_REPORT_SEQUENCE, NULL, {0, }, "post_reports_sequence", 1},
    { DB_COMMENT_MODERATION, DB_COMMENT_MODERATION_SEQUENCE, NULL, {0, }, "comment_moderations_sequence", 1},
    { DB_COMMENT_METAMODERATION, DB_COMMENT_METAMODERATION_SEQUENCE, NULL, {0, }, "comment_metamoderations_sequence", 1},
    { DB_COMMENT_REPORT, DB_COMMENT_REPORT_SEQUENCE, NULL, {0, }, "comment_reports_sequence", 1},
    { DB_MODERATION_LOG, DB_MODERATION_LOG_SEQUENCE, NULL, {0, }, "moderation_log_sequence", 1},
    { DB_MESSAGE, DB_MESSAGE_SEQUENCE, NULL, {0, }, "messages_sequence", 1},
    { DB_NOTIFICATION, DB_NOTIFICATION_SEQUENCE, NULL, {0, }, "notifications_sequence", 1},
    { DB_TAG, DB_TAG_SEQUENCE, NULL, {0, }, "tags_sequence", 1},
    { DB_MEDIA_BLOB, DB_MEDIA_BLOB_SEQUENCE, NULL, {0, }, "media_blobs_sequence", 1},
    { DB_MEDIA, DB_MEDIA_SEQUENCE, NULL, {0, }, "media_sequence", 1},
    { DB_MEDIA_SCAN, DB_MEDIA_SCAN_SEQUENCE, NULL, {0, }, "media_scans_sequence", 1},
    { DB_MEDIA_REVIEW, DB_MEDIA_REVIEW_SEQUENCE, NULL, {0, }, "media_reviews_sequence", 1},
};

static status_t close_databases(void)
{
    // Close databases in reverse order, iow primary db last.
    size_t n = sizeof databases / sizeof *databases;
    while (n) {
        struct database *db = &databases[--n]; 
        db->dbp->close(db->dbp, 0);
        db->dbp = NULL;
    }

    return success;
}

DB *bdb_server_get_db(bdb_server p, int id)
{
    (void)p;
    assert(id >= 0);
    assert((size_t)id < sizeof databases / sizeof *databases);

    return databases[id].dbp;
}

DB_SEQUENCE* bdb_server_get_sequence(bdb_server p, int id)
{
    (void)p;
    assert(id >= 0);

    size_t i, n = sizeof sequences / sizeof *sequences;
    for (i = 0; i < n; i++) {
        if (sequences[i].seqid == id)
            return sequences[i].seq;
    }

    return NULL;
}

// Checkpoint from time to time.
// Code's from the Core-C-Txn.pdf and needs more love eventually.
// meta_process FTW
static void *checkpoint_thread(void *varg)
{
    bdb_server srv = varg;

    while (!srv->shutting_down) {
        int ret = srv->envp->txn_checkpoint(srv->envp, 0, 0, 0);
        if (ret != 0) {
            srv->envp->err(srv->envp, ret, "checkpoint thread");
            exit(1);
        }

        sleep(5);
    }

    return NULL;
}

// Now sequences. They're a bit silly as they're databases, but 'special' ones.
// They're created with db_create() and are open() already, but we need
// some extra magic words
// The database is more like a backing store for the sequences.
// We have a separate table for the actual sequence of type DB_SEQUENCE.
static status_t create_sequences(void)
{
    struct sequence *seq = sequences;
    size_t i, n = sizeof sequences / sizeof *sequences;
    for (i = 0; i < n; i++) {
        memset(&seq[i].key, 0, sizeof seq[i].key);
        seq[i].key.data = seq[i].name;
        seq[i].key.size = (uint32_t)strlen(seq[i].name) + 1;
        int ret = db_sequence_create(&seq[i].seq, databases[seq[i].seqid].dbp, 0);
        if (ret != 0)
            goto init_err;

        ret = seq[i].seq->initial_value(seq[i].seq, seq[i].initial_value);
        if (ret != 0)
            goto init_err;
        
    }



    return success;

init_err:
    while(i-- > 0)  {
        seq[i].seq->close(seq[i].seq, 0);
        seq[i].seq = NULL;
    }

    return failure;

}

static status_t open_sequences(void)
{
    size_t i, n = sizeof sequences / sizeof *sequences;
    struct sequence *seq = sequences;
    uint32_t open_flags = DB_CREATE | DB_AUTO_COMMIT;

    for (i = 0; i < n; i++) {
        int ret = seq[i].seq->open(seq[i].seq, NULL, &seq[i].key, open_flags);
        if (ret != 0) {
            while(i--)
                seq[i].seq->close(seq[i].seq, 0);

            return failure;
        }
    }

    return success;
}

static status_t close_sequences(void)
{
    size_t i, n = sizeof sequences / sizeof *sequences;
    for (i = 0; i < n; i++) 
        sequences[i].seq->close(sequences[i].seq, 0);

    return success;
}

static status_t create_databases(bdb_server p)
{
    assert(p != NULL);

    size_t i, n = sizeof databases / sizeof *databases;
    for (i = 0; i < n; i++) {
        int ret = db_create(&databases[i].dbp, p->envp, 0);
        if (ret != 0) {
            while (i-- > 0) {
                struct database *db = &databases[i]; 
                db->dbp->close(db->dbp, 0);
                db->dbp = NULL;
            }

            return failure;
        }
    }

    return success;
}

// Apply database flags after creation and before opening any database.
static status_t configure_databases(void)
{
    size_t n = sizeof databases / sizeof *databases;
    for (size_t i = 0; i < n; i++) {
        struct database *db = &databases[i];
        if (db->set_flags != 0
        &&  db->dbp->set_flags(db->dbp, db->set_flags) != 0)
            return failure;
    }

    return success;
}

// Secondary keys borrow bytes from the primary key or record. DBT data
// need not be suitably aligned for a C struct pointer.
static int field_key(const DBT *src, size_t offset, size_t size, DBT *dst)
{
    assert(src != NULL);
    assert(dst != NULL);
    assert(size != 0);

    if (src->data == NULL || offset > src->size
    ||  size > src->size - offset)
        return EINVAL;

    memset(dst, 0, sizeof *dst);
    dst->data = (char *)src->data + offset;
    dst->size = (uint32_t)size;
    return 0;
}

static int get_sub_name(DB *db, const DBT *key, const DBT *data, DBT *out)
{
    (void)db;
    (void)key;
    int ret = field_key(data, offsetof(struct sub_tag, name),
        sizeof(name_t), out);
    if (ret != 0)
        return ret;

    const char *end = memchr(out->data, '\0', out->size);
    if (end == NULL)
        return EINVAL;

    out->size = (uint32_t)(end - (const char *)out->data) + 1;
    return 0;
}

// Generate the identical fixed-width secondary-key callbacks.
#define INDEX_FIELD(fn, type, field, source, unused) \
static int fn(DB *db, const DBT *key, const DBT *data, DBT *out) \
{ \
    assert(db != NULL); \
    assert(key != NULL); \
    assert(data != NULL); \
    assert(out != NULL); \
    (void)db; \
    (void)unused; \
    return field_key(source, offsetof(struct type, field), \
        sizeof(((struct type *)0)->field), out); \
}

INDEX_FIELD(get_sub_creator, sub_tag, creator_id, data, key)
INDEX_FIELD(get_post_sub, post_tag, sub_id, data, key)
INDEX_FIELD(get_post_user, post_tag, user_id, data, key)
INDEX_FIELD(get_comment_post, comment_tag, post_id, data, key)
INDEX_FIELD(get_comment_user, comment_tag, user_id, data, key)
INDEX_FIELD(get_rule_sub, rule_tag, sub_id, data, key)
INDEX_FIELD(get_relation_user, relation_key, user_id, key, data)

INDEX_FIELD(get_relation_object,
    relation_key, object_id, key, data)
INDEX_FIELD(get_blocked_moderator,
    blocked_user_tag, moderator_id, data, key)
INDEX_FIELD(get_post_moderations_post_id,
    post_moderation_tag, post_id, data, key)
INDEX_FIELD(get_post_moderations_moderator_id,
    post_moderation_tag, moderator_id, data, key)
INDEX_FIELD(get_post_metamoderations_moderation_id,
    post_metamoderation_tag, moderation_id, data, key)
INDEX_FIELD(get_post_metamoderations_user_id,
    post_metamoderation_tag, user_id, data, key)
INDEX_FIELD(get_post_reports_post_id,
    post_report_tag, post_id, data, key)
INDEX_FIELD(get_post_reports_sub_id,
    post_report_tag, sub_id, data, key)
INDEX_FIELD(get_post_reports_reporter_id,
    post_report_tag, reporter_id, data, key)
INDEX_FIELD(get_comment_moderations_comment_id,
    comment_moderation_tag, comment_id, data, key)
INDEX_FIELD(get_comment_moderations_moderator_id,
    comment_moderation_tag, moderator_id, data, key)
INDEX_FIELD(get_comment_metamoderations_moderation_id,
    comment_metamoderation_tag, moderation_id, data, key)
INDEX_FIELD(get_comment_metamoderations_user_id,
    comment_metamoderation_tag, user_id, data, key)
INDEX_FIELD(get_comment_reports_comment_id,
    comment_report_tag, comment_id, data, key)
INDEX_FIELD(get_comment_reports_sub_id,
    comment_report_tag, sub_id, data, key)
INDEX_FIELD(get_comment_reports_reporter_id,
    comment_report_tag, reporter_id, data, key)
INDEX_FIELD(get_moderation_log_moderator_id,
    moderation_log_tag, moderator_id, data, key)
INDEX_FIELD(get_messages_sender_id,
    message_tag, sender_id, data, key)
INDEX_FIELD(get_messages_recipient_id,
    message_tag, recipient_id, data, key)
INDEX_FIELD(get_notifications_user_id,
    notification_tag, user_id, data, key)

INDEX_FIELD(get_post_tag_post, post_tag_key, post_id, key, data)
INDEX_FIELD(get_post_tag_tag, post_tag_key, tag_id, key, data)

INDEX_FIELD(get_media_blob_status, media_blob_tag, status, data, key)
INDEX_FIELD(get_media_blob_id, media_tag, content_id, data, key)
INDEX_FIELD(get_media_user_id, media_tag, user_id, data, key)
INDEX_FIELD(get_media_scan_blob_id, media_scan_tag, blob_id, data, key)
INDEX_FIELD(get_media_review_blob_id, media_review_tag, blob_id, data, key)
INDEX_FIELD(get_media_review_reviewer_id, media_review_tag, reviewer_id, data, key)
INDEX_FIELD(get_post_media_post, post_media_key, post_id, key, data)
INDEX_FIELD(get_post_media_media, post_media_key, media_id, key, data)
INDEX_FIELD(get_comment_media_comment, comment_media_key, comment_id, key, data)
INDEX_FIELD(get_comment_media_media, comment_media_key, media_id, key, data)

#undef INDEX_FIELD

// Optional references do not contribute a key when absent.
static int optional_id_key(const DBT *data, size_t offset, DBT *out)
{
    assert(data != NULL);
    assert(out != NULL);

    dbid_t id;
    int ret = field_key(data, offset, sizeof id, out);
    if (ret != 0)
        return ret;
    memcpy(&id, out->data, sizeof id);
    return id == 0 ? DB_DONOTINDEX : 0;
}

#define INDEX_OPTIONAL_ID(fn, type, field) \
static int fn(DB *db, const DBT *key, const DBT *data, DBT *out) \
{ \
    assert(db != NULL); \
    assert(key != NULL); \
    assert(data != NULL); \
    assert(out != NULL); \
    (void)db; \
    (void)key; \
    return optional_id_key(data, offsetof(struct type, field), out); \
}

INDEX_OPTIONAL_ID(get_post_reports_resolved_by,
    post_report_tag, resolved_by)
INDEX_OPTIONAL_ID(get_comment_reports_resolved_by,
    comment_report_tag, resolved_by)
INDEX_OPTIONAL_ID(get_moderation_log_user_id,
    moderation_log_tag, user_id)
INDEX_OPTIONAL_ID(get_moderation_log_sub_id,
    moderation_log_tag, sub_id)
INDEX_OPTIONAL_ID(get_moderation_log_post_id,
    moderation_log_tag, post_id)
INDEX_OPTIONAL_ID(get_moderation_log_comment_id,
    moderation_log_tag, comment_id)
INDEX_OPTIONAL_ID(get_messages_parent_id,
    message_tag, parent_id)
INDEX_OPTIONAL_ID(get_notifications_actor_id,
    notification_tag, actor_id)
INDEX_OPTIONAL_ID(get_notifications_post_id,
    notification_tag, post_id)
INDEX_OPTIONAL_ID(get_notifications_comment_id,
    notification_tag, comment_id)
INDEX_OPTIONAL_ID(get_notifications_message_id,
    notification_tag, message_id)

INDEX_OPTIONAL_ID(get_user_recommender, user_tag, recommended_by_user)

#undef INDEX_OPTIONAL_ID

// Unique pairs borrow two adjacent dbid_t fields from the record.
#define INDEX_PAIR(fn, type, first, second) \
_Static_assert(offsetof(struct type, second) == \
    offsetof(struct type, first) + sizeof(dbid_t), \
    "Noncontiguous index fields"); \
static int fn(DB *db, const DBT *key, const DBT *data, DBT *out) \
{ \
    assert(db != NULL); \
    assert(key != NULL); \
    assert(data != NULL); \
    assert(out != NULL); \
    (void)db; \
    (void)key; \
    return field_key(data, offsetof(struct type, first), \
        2 * sizeof(dbid_t), out); \
}

INDEX_PAIR(get_post_moderations_unique,
    post_moderation_tag, post_id, moderator_id)
INDEX_PAIR(get_post_metamoderations_unique,
    post_metamoderation_tag, moderation_id, user_id)
INDEX_PAIR(get_comment_moderations_unique,
    comment_moderation_tag, comment_id, moderator_id)
INDEX_PAIR(get_comment_metamoderations_unique,
    comment_metamoderation_tag, moderation_id, user_id)

#undef INDEX_PAIR


static int get_comment_parent(DB *db, const DBT *key, const DBT *data,
    DBT *out)
{
    (void)db;
    (void)key;
    dbid_t parent;
    int ret = field_key(data, offsetof(struct comment_tag, parent_id),
        sizeof parent, out);
    if (ret != 0)
        return ret;

    memcpy(&parent, out->data, sizeof parent);
    // Root comments have no parent; find them via the post index.
    return parent == 0 ? DB_DONOTINDEX : 0;
}

static int get_tag_name(DB *db, const DBT *key, const DBT *data, DBT *out)
{
    assert(db != NULL);
    assert(key != NULL);
    assert(data != NULL);
    assert(out != NULL);
    (void)db;
    (void)key;
    int ret = field_key(data, offsetof(struct tag_tag, name),
        sizeof(name_t), out);
    if (ret != 0)
        return ret;
    const char *end = memchr(out->data, '\0', out->size);
    if (end == NULL || end == out->data)
        return EINVAL;
    out->size = (uint32_t)(end - (const char *)out->data) + 1;
    return 0;
}

static int get_media_blob_sha256(DB *db, const DBT *key,
    const DBT *data, DBT *out)
{
    assert(db != NULL);
    assert(key != NULL);
    assert(data != NULL);
    assert(out != NULL);
    (void)db;
    (void)key;
    int ret = field_key(data, offsetof(struct media_blob_tag, sha256),
        sizeof(sha256_t), out);
    if (ret != 0)
        return ret;
    const char *hex = out->data;
    for (size_t i = 0; i < sizeof(sha256_t) - 1; i++) {
        if (!((hex[i] >= '0' && hex[i] <= '9')
        ||    (hex[i] >= 'a' && hex[i] <= 'f')))
            return EINVAL;
    }
    if (hex[sizeof(sha256_t) - 1] != '\0')
        return EINVAL;
    return 0;
}

const struct association {
    int primary;
    int secondary;
    int (*callback)(DB *, const DBT *, const DBT *, DBT *);
    uint32_t flags;
} associations[] = {
    { DB_USER_USER, DB_USER_NAME,  get_user_name,  DB_AUTO_COMMIT },
    { DB_USER_USER, DB_USER_NICK,  get_user_nick,  DB_AUTO_COMMIT },
    { DB_USER_USER, DB_USER_EMAIL, get_user_email, DB_AUTO_COMMIT },

    // Populate new secondary indexes when they are first associated.
    { DB_SUB_SUB, DB_SUB_NAME,
        get_sub_name, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_SUB, DB_SUB_CREATOR,
        get_sub_creator, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_POST, DB_POST_SUB,
        get_post_sub, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_POST, DB_POST_USER,
        get_post_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_POST_COMMENT, DB_COMMENT_POST,
        get_comment_post, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_POST_COMMENT, DB_COMMENT_USER,
        get_comment_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_POST_COMMENT, DB_COMMENT_PARENT,
        get_comment_parent, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_RULES, DB_RULE_SUB,
        get_rule_sub, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_MODERATORS, DB_MODERATOR_USER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_SUBSCRIBERS, DB_SUBSCRIBER_USER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_BLOCKED_USERS, DB_BLOCKED_USER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_VOTE, DB_POST_VOTE_USER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_VOTE, DB_COMMENT_VOTE_USER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },

    // Each foreign-key field has an index for later FK association.
    { DB_SUB_MODERATORS, DB_MODERATOR_SUB,
        get_relation_object, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_SUBSCRIBERS, DB_SUBSCRIBER_SUB,
        get_relation_object, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_BLOCKED_USERS, DB_BLOCKED_SUB,
        get_relation_object, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_VOTE, DB_POST_VOTE_POST,
        get_relation_object, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_VOTE, DB_COMMENT_VOTE_COMMENT,
        get_relation_object, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_BLOCKED_USERS, DB_BLOCKED_MODERATOR,
        get_blocked_moderator, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_MODERATION, DB_POST_MODERATION_POST,
        get_post_moderations_post_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_MODERATION, DB_POST_MODERATION_MODERATOR,
        get_post_moderations_moderator_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_MODERATION, DB_POST_MODERATION_UNIQUE,
        get_post_moderations_unique, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_METAMODERATION, DB_POST_METAMODERATION_MODERATION,
        get_post_metamoderations_moderation_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_METAMODERATION, DB_POST_METAMODERATION_USER,
        get_post_metamoderations_user_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_METAMODERATION, DB_POST_METAMODERATION_UNIQUE,
        get_post_metamoderations_unique, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_REPORT, DB_POST_REPORT_POST,
        get_post_reports_post_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_REPORT, DB_POST_REPORT_SUB,
        get_post_reports_sub_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_REPORT, DB_POST_REPORT_REPORTER,
        get_post_reports_reporter_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_REPORT, DB_POST_REPORT_RESOLVER,
        get_post_reports_resolved_by, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SAVED_POST, DB_SAVED_POST_POST,
        get_relation_object, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SAVED_POST, DB_SAVED_POST_USER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_MODERATION, DB_COMMENT_MODERATION_COMMENT,
        get_comment_moderations_comment_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_MODERATION, DB_COMMENT_MODERATION_MODERATOR,
        get_comment_moderations_moderator_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_MODERATION, DB_COMMENT_MODERATION_UNIQUE,
        get_comment_moderations_unique, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_METAMODERATION, DB_COMMENT_METAMODERATION_MODERATION,
        get_comment_metamoderations_moderation_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_METAMODERATION, DB_COMMENT_METAMODERATION_USER,
        get_comment_metamoderations_user_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_METAMODERATION, DB_COMMENT_METAMODERATION_UNIQUE,
        get_comment_metamoderations_unique, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_REPORT, DB_COMMENT_REPORT_COMMENT,
        get_comment_reports_comment_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_REPORT, DB_COMMENT_REPORT_SUB,
        get_comment_reports_sub_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_REPORT, DB_COMMENT_REPORT_REPORTER,
        get_comment_reports_reporter_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_REPORT, DB_COMMENT_REPORT_RESOLVER,
        get_comment_reports_resolved_by, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SAVED_COMMENT, DB_SAVED_COMMENT_COMMENT,
        get_relation_object, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SAVED_COMMENT, DB_SAVED_COMMENT_USER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MODERATION_LOG, DB_MODERATION_LOG_MODERATOR,
        get_moderation_log_moderator_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MODERATION_LOG, DB_MODERATION_LOG_USER,
        get_moderation_log_user_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MODERATION_LOG, DB_MODERATION_LOG_SUB,
        get_moderation_log_sub_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MODERATION_LOG, DB_MODERATION_LOG_POST,
        get_moderation_log_post_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MODERATION_LOG, DB_MODERATION_LOG_COMMENT,
        get_moderation_log_comment_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_IGNORED_USER, DB_IGNORED_USER_TARGET,
        get_relation_object, DB_AUTO_COMMIT | DB_CREATE },
    { DB_IGNORED_USER, DB_IGNORED_USER_OWNER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MESSAGE, DB_MESSAGE_SENDER,
        get_messages_sender_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MESSAGE, DB_MESSAGE_RECIPIENT,
        get_messages_recipient_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MESSAGE, DB_MESSAGE_PARENT,
        get_messages_parent_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_NOTIFICATION, DB_NOTIFICATION_USER,
        get_notifications_user_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_NOTIFICATION, DB_NOTIFICATION_ACTOR,
        get_notifications_actor_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_NOTIFICATION, DB_NOTIFICATION_POST,
        get_notifications_post_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_NOTIFICATION, DB_NOTIFICATION_COMMENT,
        get_notifications_comment_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_NOTIFICATION, DB_NOTIFICATION_MESSAGE,
        get_notifications_message_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_TAG, DB_TAG_NAME,
        get_tag_name, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_TAG, DB_POST_TAG_POST,
        get_post_tag_post, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_TAG, DB_POST_TAG_TAG,
        get_post_tag_tag, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MEDIA_BLOB, DB_MEDIA_BLOB_SHA256,
        get_media_blob_sha256, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MEDIA_BLOB, DB_MEDIA_BLOB_STATUS,
        get_media_blob_status, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MEDIA, DB_MEDIA_BLOB_ID,
        get_media_blob_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MEDIA, DB_MEDIA_USER,
        get_media_user_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MEDIA_SCAN, DB_MEDIA_SCAN_BLOB,
        get_media_scan_blob_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MEDIA_REVIEW, DB_MEDIA_REVIEW_BLOB,
        get_media_review_blob_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_MEDIA_REVIEW, DB_MEDIA_REVIEW_REVIEWER,
        get_media_review_reviewer_id, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_MEDIA, DB_POST_MEDIA_POST,
        get_post_media_post, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_MEDIA, DB_POST_MEDIA_MEDIA,
        get_post_media_media, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_MEDIA, DB_COMMENT_MEDIA_COMMENT,
        get_comment_media_comment, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_MEDIA, DB_COMMENT_MEDIA_MEDIA,
        get_comment_media_media, DB_AUTO_COMMIT | DB_CREATE },
    { DB_USER_USER, DB_USER_RECOMMENDER,
        get_user_recommender, DB_AUTO_COMMIT | DB_CREATE },
};


// Associate primary db with secondary ones. 
static status_t associate_databases(void)
{
    size_t n = sizeof associations / sizeof *associations;

    for (size_t i = 0; i < n; i++) {
        const struct association *a = &associations[i];

        DB *primary = databases[a->primary].dbp;
        DB *secondary = databases[a->secondary].dbp;

        int ret = primary->associate(primary, NULL, secondary, a->callback, a->flags);

        if (ret != 0)
            return failure;
    }

    return success;
}

// Foreign keys are defined on secondary indexes. Only independent leaf
// records can be deleted by BDB itself. Operations that affect counters,
// history or shared content must explicitly remove/reassign references
// in the same transaction before deleting the referenced record.
static const struct foreign_association {
    int foreign;
    int secondary;
    uint32_t flags;
} foreign_associations[] = {
    { DB_USER_USER,
        DB_SUB_CREATOR, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_POST_USER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_COMMENT_USER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_MODERATOR_USER, DB_FOREIGN_CASCADE },
    { DB_USER_USER,
        DB_SUBSCRIBER_USER, DB_FOREIGN_CASCADE },
    { DB_USER_USER,
        DB_BLOCKED_USER, DB_FOREIGN_CASCADE },
    { DB_USER_USER,
        DB_BLOCKED_MODERATOR, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_POST_VOTE_USER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_COMMENT_VOTE_USER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_POST_MODERATION_MODERATOR, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_POST_METAMODERATION_USER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_POST_REPORT_REPORTER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_POST_REPORT_RESOLVER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_SAVED_POST_USER, DB_FOREIGN_CASCADE },
    { DB_USER_USER,
        DB_COMMENT_MODERATION_MODERATOR, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_COMMENT_METAMODERATION_USER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_COMMENT_REPORT_REPORTER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_COMMENT_REPORT_RESOLVER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_SAVED_COMMENT_USER, DB_FOREIGN_CASCADE },
    { DB_USER_USER,
        DB_MODERATION_LOG_MODERATOR, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_MODERATION_LOG_USER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_IGNORED_USER_TARGET, DB_FOREIGN_CASCADE },
    { DB_USER_USER,
        DB_IGNORED_USER_OWNER, DB_FOREIGN_CASCADE },
    { DB_USER_USER,
        DB_MESSAGE_SENDER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_MESSAGE_RECIPIENT, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_NOTIFICATION_USER, DB_FOREIGN_CASCADE },
    { DB_USER_USER,
        DB_NOTIFICATION_ACTOR, DB_FOREIGN_CASCADE },
    { DB_USER_USER,
        DB_MEDIA_USER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_MEDIA_REVIEW_REVIEWER, DB_FOREIGN_ABORT },
    { DB_USER_USER,
        DB_USER_RECOMMENDER, DB_FOREIGN_ABORT },

    { DB_SUB_SUB,
        DB_POST_SUB, DB_FOREIGN_ABORT },
    { DB_SUB_SUB,
        DB_RULE_SUB, DB_FOREIGN_CASCADE },
    { DB_SUB_SUB,
        DB_MODERATOR_SUB, DB_FOREIGN_CASCADE },
    { DB_SUB_SUB,
        DB_SUBSCRIBER_SUB, DB_FOREIGN_CASCADE },
    { DB_SUB_SUB,
        DB_BLOCKED_SUB, DB_FOREIGN_CASCADE },
    { DB_SUB_SUB,
        DB_POST_REPORT_SUB, DB_FOREIGN_ABORT },
    { DB_SUB_SUB,
        DB_COMMENT_REPORT_SUB, DB_FOREIGN_ABORT },
    { DB_SUB_SUB,
        DB_MODERATION_LOG_SUB, DB_FOREIGN_ABORT },

    { DB_SUB_POST,
        DB_COMMENT_POST, DB_FOREIGN_ABORT },
    { DB_SUB_POST,
        DB_POST_VOTE_POST, DB_FOREIGN_ABORT },
    { DB_SUB_POST,
        DB_POST_MODERATION_POST, DB_FOREIGN_ABORT },
    { DB_SUB_POST,
        DB_POST_REPORT_POST, DB_FOREIGN_ABORT },
    { DB_SUB_POST,
        DB_SAVED_POST_POST, DB_FOREIGN_CASCADE },
    { DB_SUB_POST,
        DB_MODERATION_LOG_POST, DB_FOREIGN_ABORT },
    { DB_SUB_POST,
        DB_NOTIFICATION_POST, DB_FOREIGN_CASCADE },
    { DB_SUB_POST,
        DB_POST_TAG_POST, DB_FOREIGN_ABORT },
    { DB_SUB_POST,
        DB_POST_MEDIA_POST, DB_FOREIGN_ABORT },

    { DB_SUB_POST_COMMENT,
        DB_COMMENT_PARENT, DB_FOREIGN_ABORT },
    { DB_SUB_POST_COMMENT,
        DB_COMMENT_VOTE_COMMENT, DB_FOREIGN_ABORT },
    { DB_SUB_POST_COMMENT,
        DB_COMMENT_MODERATION_COMMENT, DB_FOREIGN_ABORT },
    { DB_SUB_POST_COMMENT,
        DB_COMMENT_REPORT_COMMENT, DB_FOREIGN_ABORT },
    { DB_SUB_POST_COMMENT,
        DB_SAVED_COMMENT_COMMENT, DB_FOREIGN_CASCADE },
    { DB_SUB_POST_COMMENT,
        DB_MODERATION_LOG_COMMENT, DB_FOREIGN_ABORT },
    { DB_SUB_POST_COMMENT,
        DB_NOTIFICATION_COMMENT, DB_FOREIGN_CASCADE },
    { DB_SUB_POST_COMMENT,
        DB_COMMENT_MEDIA_COMMENT, DB_FOREIGN_ABORT },

    { DB_POST_MODERATION,
        DB_POST_METAMODERATION_MODERATION, DB_FOREIGN_ABORT },

    { DB_COMMENT_MODERATION,
        DB_COMMENT_METAMODERATION_MODERATION, DB_FOREIGN_ABORT },

    { DB_MESSAGE,
        DB_MESSAGE_PARENT, DB_FOREIGN_ABORT },
    { DB_MESSAGE,
        DB_NOTIFICATION_MESSAGE, DB_FOREIGN_CASCADE },

    { DB_TAG,
        DB_POST_TAG_TAG, DB_FOREIGN_ABORT },

    { DB_MEDIA_BLOB,
        DB_MEDIA_BLOB_ID, DB_FOREIGN_ABORT },
    { DB_MEDIA_BLOB,
        DB_MEDIA_SCAN_BLOB, DB_FOREIGN_ABORT },
    { DB_MEDIA_BLOB,
        DB_MEDIA_REVIEW_BLOB, DB_FOREIGN_ABORT },

    { DB_MEDIA,
        DB_POST_MEDIA_MEDIA, DB_FOREIGN_ABORT },
    { DB_MEDIA,
        DB_COMMENT_MEDIA_MEDIA, DB_FOREIGN_ABORT },
};

static status_t associate_foreign_databases(void)
{
    size_t n = sizeof foreign_associations / sizeof *foreign_associations;
    for (size_t i = 0; i < n; i++) {
        const struct foreign_association *a = &foreign_associations[i];
        DB *foreign = databases[a->foreign].dbp;
        DB *secondary = databases[a->secondary].dbp;
        assert(foreign != NULL);
        assert(secondary != NULL);

        int ret = foreign->associate_foreign(foreign, secondary,
            NULL, a->flags);
        if (ret != 0) {
            fprintf(stderr, "foreign association %s -> %s: %s\n",
                databases[a->secondary].diskfile,
                databases[a->foreign].diskfile, db_strerror(ret));
            return failure;
        }
    }

    return success;
}

// create and open the databases, sequences and associations
static status_t open_databases(void)
{
    struct database *db = databases;
    
    size_t i, n = sizeof databases / sizeof *databases;
    for (i = 0; i < n; i++) {
        int ret = db[i].dbp->open(db[i].dbp, NULL, db[i].diskfile,
            db[i].logical_db_name, db[i].access, db[i].open_flags,
            db[i].mode);

        if (ret != 0) {
            while (i-- > 0)
                databases[i].dbp->close(databases[i].dbp, 0);
            
            return failure;
        }
    }

    if (!associate_databases() || !associate_foreign_databases()) {
        close_databases();
        return failure;
    }

    return success;
}

// Set up the environment
static const uint32_t env_flags 
    = DB_CREATE 
    | DB_INIT_LOCK 
    | DB_INIT_LOG 
    | DB_INIT_MPOOL 
    | DB_THREAD 
    | DB_INIT_TXN;

static status_t open_environment(bdb_server p)
{
    assert(p != NULL);
    DB_ENV *envp = NULL;
    p->checkpoint_tid = 0;

    int ret = db_env_create(&envp, 0);
    if (ret != 0)
        return failure;

    ret = envp->set_flags(envp, DB_TXN_WRITE_NOSYNC, 1);
    if (ret != 0)
        goto err;

    // Resolve lock cycles before they can stall the worker pool.
    ret = envp->set_lk_detect(envp, DB_LOCK_DEFAULT);
    if (ret != 0)
        goto err;

    ret = envp->open(envp, p->homedir, env_flags, 0);
    if (ret != 0)
        goto err;

    p->envp = envp;
    return success;

err:
    envp->close(envp, 0);
    return failure;
}

static void close_environment(bdb_server p)
{
    assert(p != NULL);
    p->envp->close(p->envp, 0);
    p->envp = NULL;
}

status_t bdb_server_do_func(void *v)
{
    // We need a DB Environment since we want transactions et.al.
    bdb_server p = v;
    assert(p != NULL);

    if (!open_environment(p))
        return failure;

    if (!create_databases(p))
        goto err_create_db;

    if (!configure_databases()) {
        close_databases();
        goto err_open_db;
    }

    // Open all databases
    status_t rc = open_databases();
    if (rc == failure)
        goto err_open_db;

    if (!create_sequences()) 
        goto err_create_sequences;

    if (!open_sequences())
        goto err_open_sequences;

    // Now we seem to need to deal with checkpoint ourselves.
    int ret = pthread_create(&p->checkpoint_tid, NULL, checkpoint_thread, p);
    if (ret != 0)
        goto err_thread;

    // No requests can be admitted before successful startup.
    request_sync(pthread_mutex_lock(&p->request_lock));
    p->accepting_requests = true;
    request_sync(pthread_mutex_unlock(&p->request_lock));
    return success;

err_thread:
    close_sequences();

err_create_sequences:
err_open_sequences:
    close_databases();

err_open_db:
err_create_db:
    p->envp->close(p->envp, 0);
    p->envp = NULL;
    return failure;
}

// If do_func() failed, we need to reverse whatever do_func() did
// So kill checkpoint thread, close all databases, close env. 
status_t bdb_server_undo_func(void *v)
{
    bdb_server p = v;
    assert(p != NULL);
    bdb_server_drain_requests(p);

    // Stop the checkpoint thread
    p->shutting_down = true;
    pthread_join(p->checkpoint_tid, NULL);

    close_sequences();
    close_databases();

    // Close the environment too
    int ret = p->envp->close(p->envp, 0);
    if (ret != 0)
        fprintf(stderr, "env close failed: %s\n", db_strerror(ret));

    return ret == 0 ? success : failure;
}

status_t bdb_server_run_func(void *v)
{
    bdb_server p = v;
    (void)p;
    return success;
}

status_t bdb_server_shutdown_func(void *v)
{
    bdb_server p = v;
    assert(p != NULL);

    // Keep storage and the checkpoint thread alive until requests drain.
    bdb_server_drain_requests(p);
    p->shutting_down = true;
    pthread_join(p->checkpoint_tid, NULL);

    // clean up, as in close stuff
    close_sequences();
    close_databases();

    // Close the environment too
    close_environment(p);
    return success;
}

                 
bdb_server bdb_server_new(void)
{
    bdb_server new = calloc(1, sizeof *new);
    if (new == NULL)
        return NULL;

    int err = pthread_mutex_init(&new->request_lock, NULL);
    if (err != 0) {
        free(new);
        errno = err;
        return NULL;
    }
    err = pthread_cond_init(&new->requests_drained, NULL);
    if (err != 0) {
        request_sync(pthread_mutex_destroy(&new->request_lock));
        free(new);
        errno = err;
        return NULL;
    }
    new->accepting_requests = false;
    new->pending_requests = 0;

    new->envp = NULL;
    new->homedir = ".";
    new->checkpoint_tid = 0;
    new->shutting_down = false;
    new->envp = NULL;

    atomic_init(&new->shutting_down, 0);
    atomic_init(&new->ncommits, 0);
    atomic_init(&new->ncommit_failures, 0);
    atomic_init(&new->nrollbacks, 0);
    atomic_init(&new->nrollback_failures, 0);

    return new;
}

void bdb_server_free(bdb_server this)
{
    if (this != NULL) {
        // The caller must have stopped all callbacks before free.
        assert(this->pending_requests == 0);
        request_sync(pthread_cond_destroy(&this->requests_drained));
        request_sync(pthread_mutex_destroy(&this->request_lock));
        free(this);
    }
}


DB_TXN* bdb_server_begin(bdb_server p)
{
    assert(p != NULL);
    DB_TXN *txn = NULL;
    int ret = p->envp->txn_begin(p->envp, NULL, &txn, 0);
    if (ret != 0)
        return NULL;

    return txn;
}

status_t bdb_server_commit(bdb_server p, DB_TXN *txn)
{
    assert(p != NULL);
    assert(txn != NULL);

    int ret = txn->commit(txn, 0);
    if (ret == 0) {
        p->ncommits++;
        return success;
    }

    p->ncommit_failures++;
    return failure;
}


status_t bdb_server_rollback(bdb_server p, DB_TXN *txn)
{
    assert(p != NULL);
    assert(txn != NULL);

    int ret = txn->abort(txn);
    if (ret == 0) {
        p->nrollbacks++;
        return success;
    }

    p->nrollback_failures++;
    return failure;
}

