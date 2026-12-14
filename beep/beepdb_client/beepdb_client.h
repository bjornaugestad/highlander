#ifndef BEEPDB_CLIENT_H
#define BEEPDB_CLIENT_H

#include <beep_user.h>
#include <beep_sub.h>
#include <beep_subscriber.h>
#include <beep_moderator.h>
#include <beep_rule.h>
#include <beep_blocked_user.h>
#include <beep_post.h>
#include <beep_comment.h>
#include <beep_vote.h>

#ifdef __cplusplus
extern "C" {
#endif

// A vote is (1,0) or (0,1). Set inserts or replaces atomically;
// created is immutable once inserted. Set leaves its input unchanged.
// Get/delete of a missing vote fail with ENOENT. Delete removes the vote.
// Self-votes are permitted. Counters track current votes received.
// Success preserves errno; failed reads leave outputs unchanged.
status_t post_vote_set(connection conn, dbid_t post_id,
    dbid_t user_id, Vote p);
status_t post_vote_get(connection conn, dbid_t post_id,
    dbid_t user_id, Vote p);
status_t post_vote_delete(connection conn, dbid_t post_id, dbid_t user_id);
// B-tree order, after is the last counterpart ID (0 first); limit 1..64.
// An unknown positive ID returns an empty page.
status_t post_vote_list_by_post(connection conn, dbid_t post_id,
    dbid_t after, struct vote_entry *entries, uint32_t limit, uint32_t *count);
status_t post_vote_list_by_user(connection conn, dbid_t user_id,
    dbid_t after, struct vote_entry *entries, uint32_t limit, uint32_t *count);

status_t comment_vote_set(connection conn, dbid_t comment_id,
    dbid_t user_id, Vote p);
status_t comment_vote_get(connection conn, dbid_t comment_id,
    dbid_t user_id, Vote p);
status_t comment_vote_delete(connection conn, dbid_t comment_id, dbid_t user_id);
// B-tree order, after is the last counterpart ID (0 first); limit 1..64.
// An unknown positive ID returns an empty page.
status_t comment_vote_list_by_comment(connection conn, dbid_t comment_id,
    dbid_t after, struct vote_entry *entries, uint32_t limit, uint32_t *count);
status_t comment_vote_list_by_user(connection conn, dbid_t user_id,
    dbid_t after, struct vote_entry *entries, uint32_t limit, uint32_t *count);

// Parent == 0 denotes a root comment; otherwise the parent must
// already exist on the same post. ID, post, parent, author and created
// are immutable. Add/delete maintain User.comments in one transaction.
// Outputs and errno follow the same contract as Post operations.
status_t comment_add(connection conn, Comment p);
status_t comment_get_by_id(connection conn, dbid_t id, Comment p);
status_t comment_update_text(connection conn, dbid_t id, const char *val,
    timestamp modified);
status_t comment_update_flags(connection conn, dbid_t id,
    uint32_t set, uint32_t clear);
status_t comment_delete(connection conn, dbid_t id);
// B-tree order, 0 starts the scan. Use the last returned ID as after.
// The by_post list includes roots and replies; by_parent lists direct
// replies to a positive parent ID. Empty pages succeed. Limit is 1..64.
// comments points to limit distinct initialized Comment objects.
status_t comment_list_by_post(connection conn, dbid_t post_id, dbid_t after,
    Comment *comments, uint32_t limit, uint32_t *count);
status_t comment_list_by_user(connection conn, dbid_t user_id, dbid_t after,
    Comment *comments, uint32_t limit, uint32_t *count);
status_t comment_list_by_parent(connection conn, dbid_t parent_id,
    dbid_t after, Comment *comments, uint32_t limit, uint32_t *count);

// IDs, author, sub and created are immutable after insertion.
// Add requires zero vote/moderation counters and assigns ID after commit.
// Add/delete update the author's post count in the same transaction.
// All operations preserve errno on success. Failed reads leave outputs
// unchanged. Text edits also set the caller-supplied modified timestamp.
status_t post_add(connection conn, Post p);
status_t post_get_by_id(connection conn, dbid_t id, Post p);
status_t post_update_title(connection conn, dbid_t id, const char *val,
    timestamp modified);
status_t post_update_url(connection conn, dbid_t id, const char *val,
    timestamp modified);
status_t post_update_text(connection conn, dbid_t id, const char *val,
    timestamp modified);
status_t post_update_flags(connection conn, dbid_t id,
    uint32_t set, uint32_t clear);
status_t post_delete(connection conn, dbid_t id);
// B-tree key order. after == 0 starts the scan. Use the last returned ID.
// posts contains limit distinct initialized Post objects. Empty pages
// succeed. On failure, posts and count are unchanged.
status_t post_list_by_sub(connection conn, dbid_t sub_id, dbid_t after,
    Post *posts, uint32_t limit, uint32_t *count);
status_t post_list_by_user(connection conn, dbid_t user_id, dbid_t after,
    Post *posts, uint32_t limit, uint32_t *count);

// IDs must be positive. Created and moderator_id are immutable.
// Time values are caller supplied; expired records remain queryable.
// Duplicate pairs fail with EEXIST; missing records with ENOENT.
// On failure, output objects and counts are unchanged.
status_t blocked_user_add(connection conn, dbid_t sub_id, dbid_t user_id,
    BlockedUser p);
status_t blocked_user_get(connection conn, dbid_t sub_id, dbid_t user_id,
    BlockedUser p);
status_t blocked_user_delete(connection conn, dbid_t sub_id, dbid_t user_id);
status_t blocked_user_update_expires(connection conn, dbid_t sub_id,
    dbid_t user_id, timestamp expires);
status_t blocked_user_update_reason(connection conn, dbid_t sub_id,
    dbid_t user_id, const char *reason);
// B-tree order, 0 starts the scan. after is the last counterpart ID.
status_t blocked_user_list_by_sub(connection conn, dbid_t sub_id,
    dbid_t after, struct blocked_user_entry *entries,
    uint32_t limit, uint32_t *count);
status_t blocked_user_list_by_user(connection conn, dbid_t user_id,
    dbid_t after, struct blocked_user_entry *entries,
    uint32_t limit, uint32_t *count);

// Rule ID and sub_id are immutable after insertion. Position is a
// caller-managed display order; duplicate positions are permitted.
status_t rule_add(connection conn, Rule p);
status_t rule_get_by_id(connection conn, dbid_t id, Rule p);
status_t rule_update_text(connection conn, dbid_t id, const char *val);
status_t rule_update_position(connection conn, dbid_t id, uint32_t val);
status_t rule_delete(connection conn, dbid_t id);
// B-tree key order, not position order. after == 0 starts the scan.
// rules points to limit distinct initialized Rule objects. On failure,
// rules and count are unchanged. Empty pages succeed.
status_t rule_list_by_sub(connection conn, dbid_t sub_id, dbid_t after,
    Rule *rules, uint32_t limit, uint32_t *count);

// Both IDs must be positive. Created is supplied by the caller.
// A duplicate subscription fails with EEXIST. Get/delete of a missing
// subscription fails with ENOENT. Get leaves p unchanged on failure.
// All operations preserve errno on success.
status_t subscriber_add(connection conn, dbid_t sub_id, dbid_t user_id,
    Subscriber p);
status_t subscriber_get(connection conn, dbid_t sub_id, dbid_t user_id,
    Subscriber p);
status_t subscriber_delete(connection conn, dbid_t sub_id, dbid_t user_id);
// B-tree key order. after is the last returned counterpart ID (0 first).
// Entries and count are unchanged on failure; empty pages succeed.
// An unknown positive sub/user ID returns an empty page.
status_t subscriber_list_by_sub(connection conn, dbid_t sub_id,
    dbid_t after, struct subscriber_entry *entries,
    uint32_t limit, uint32_t *count);
status_t subscriber_list_by_user(connection conn, dbid_t user_id,
    dbid_t after, struct subscriber_entry *entries,
    uint32_t limit, uint32_t *count);

// Both IDs must be positive. Created is supplied by the caller.
// A duplicate moderator relation fails with EEXIST. Get/delete of a missing
// moderator relation fails with ENOENT. Get leaves p unchanged on failure.
// All operations preserve errno on success.
status_t moderator_add(connection conn, dbid_t sub_id, dbid_t user_id,
    Moderator p);
status_t moderator_get(connection conn, dbid_t sub_id, dbid_t user_id,
    Moderator p);
status_t moderator_delete(connection conn, dbid_t sub_id, dbid_t user_id);
// Set/clear disjoint permission bits atomically; created is immutable.
status_t moderator_update_permissions(connection conn, dbid_t sub_id,
    dbid_t user_id, uint32_t set, uint32_t clear);
// B-tree key order. after is the last returned counterpart ID (0 first).
// Entries and count are unchanged on failure; empty pages succeed.
// An unknown positive sub/user ID returns an empty page.
status_t moderator_list_by_sub(connection conn, dbid_t sub_id,
    dbid_t after, struct moderator_entry *entries,
    uint32_t limit, uint32_t *count);
status_t moderator_list_by_user(connection conn, dbid_t user_id,
    dbid_t after, struct moderator_entry *entries,
    uint32_t limit, uint32_t *count);

// Sub operations follow the same ownership and errno rules as User.
// Add assigns id only after commit; creator_id and created are immutable.
status_t sub_add(connection conn, Sub p);
status_t sub_get_by_id(connection conn, dbid_t id, Sub p);
status_t sub_get_by_name(connection conn, const char *name, Sub p);
status_t sub_update_name(connection conn, dbid_t id, const char *val);
status_t sub_update_title(connection conn, dbid_t id, const char *val);
status_t sub_update_description(connection conn, dbid_t id,
    const char *val);
status_t sub_update_flags(connection conn, dbid_t id,
    uint32_t set, uint32_t clear);
status_t sub_delete(connection conn, dbid_t id);
// B-tree key order; after == 0 starts the scan. Use the last returned ID
// for the next page. Each page is a separate transaction.
// subs points to limit distinct initialized Sub objects. Limit is 1..64.
// On failure, subs and count are unchanged. Empty pages succeed.
// An unknown positive creator returns an empty page.
status_t sub_list(connection conn, dbid_t after, Sub *subs,
    uint32_t limit, uint32_t *count);
status_t sub_list_by_creator(connection conn, dbid_t creator,
    dbid_t after, Sub *subs, uint32_t limit, uint32_t *count);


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
// A page in database key order, not necessarily numerical ID order.
// after == 0 starts a scan; otherwise pass the last returned ID.
// users points to limit distinct, initialized User objects.
// 1 <= limit <= BEEP_USER_PAGE_MAX; zero returned records is EOF.
// On failure, users and count are unchanged. No cross-page snapshot.
// A positive recommender with no recommendations returns an empty page.
status_t user_list(connection conn, dbid_t after, User *users,
    uint32_t limit, uint32_t *count);
status_t user_list_recommended_by(connection conn, dbid_t recommender,
    dbid_t after, User *users, uint32_t limit, uint32_t *count);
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
