# Beep database CLI tools

These tools use the public libbeepdb_client API and TCP to localhost.
They do not access Berkeley DB or bypass the daemon. The default port
is 3000; specify `-p port` before positional arguments to override it.

    beep_user_add [-p port] name nick email created [recommended_by_user]
    beep_user_get [-p port] id field
    beep_user_get [-p port] name|nick|email key field
    beep_user_delete [-p port] id
    beep_user_list [-p port] after limit
    beep_user_list [-p port] recommended_by recommender after limit
    beep_user_update [-p port] id field value
    beep_user_update [-p port] id flags set clear
    beep_user_update [-p port] id modpoints points expires
    beep_sub_add [-p port] creator created name title description
    beep_sub_get [-p port] id field
    beep_sub_get [-p port] name key field
    beep_sub_update [-p port] id name|title|description value
    beep_sub_update [-p port] id flags set clear
    beep_sub_delete [-p port] id
    beep_sub_list [-p port] after limit
    beep_sub_list [-p port] by_creator creator after limit
    beep_subscriber_add [-p port] sub_id user_id created
    beep_subscriber_get [-p port] sub_id user_id
    beep_subscriber_delete [-p port] sub_id user_id
    beep_subscriber_list [-p port] by_sub|by_user id after limit

Subscriber add/delete produce no stdout; get prints created.
List prints counterpart IDs, one per line, in B-tree key order.
The list API returns both IDs and created for each subscription.

    beep_moderator_add [-p port] sub_id user_id created permissions
    beep_moderator_get [-p port] sub_id user_id created|permissions
    beep_moderator_delete [-p port] sub_id user_id
    beep_moderator_list [-p port] by_sub|by_user id after limit
    beep_moderator_update [-p port] sub_id user_id set clear

Moderator add/delete/update produce no stdout. Get prints one field.
Permissions are uint32_t bitmasks; set and clear must be disjoint.
List prints counterpart IDs, as for subscribers.

    beep_rule_add [-p port] sub_id position text
    beep_rule_get [-p port] id id|sub_id|position|text
    beep_rule_update [-p port] id position|text value
    beep_rule_delete [-p port] id
    beep_rule_list [-p port] sub_id after limit

Rule add prints its assigned ID. Get prints one field. Update/delete
produce no stdout. List prints rule IDs in B-tree key order, not display
position order. Position is a caller-managed uint32_t; duplicates and
empty text are permitted. Deleting a Sub cascades to its rules.

    beep_blocked_user_add [-p port] sub_id user_id moderator_id created expires reason
    beep_blocked_user_get [-p port] sub_id user_id moderator_id|created|expires|reason
    beep_blocked_user_update [-p port] sub_id user_id expires|reason value
    beep_blocked_user_delete [-p port] sub_id user_id
    beep_blocked_user_list [-p port] by_sub|by_user id after limit

Add/delete/update produce no stdout. Get prints one field. List prints
counterpart IDs, as for subscribers. Expiration is stored as supplied;
records are not filtered by time. Issuer and created are immutable.
Deleting a blocked User or Sub cascades; deleting an issuer with
remaining references fails with EBUSY. The application determines
moderator authorization and expiration policy.

    beep_post_add [-p port] sub_id user_id created title url text
    beep_post_get [-p port] id field
    beep_post_update [-p port] id title|url|text value modified
    beep_post_update [-p port] id flags set clear
    beep_post_delete [-p port] id
    beep_post_list [-p port] by_sub|by_user id after limit

Post add prints the assigned ID. Get accepts all Post getter names
without the post_ prefix. Text edits set modified atomically; flags
edits leave it unchanged. Add/delete change the author's posts count.
Deletion is restricted while dependent content remains. List prints
post IDs in B-tree key order. Empty title/url/text are permitted.

    beep_comment_add [-p port] post_id user_id parent_id created text
    beep_comment_get [-p port] id field
    beep_comment_update [-p port] id text value modified
    beep_comment_update [-p port] id flags set clear
    beep_comment_delete [-p port] id
    beep_comment_list [-p port] by_post|by_user|by_parent id after limit

Comment add prints its assigned ID. Parent ID zero means root; nonzero
parents must belong to the same post. Get accepts all Comment getter
names without the comment_ prefix. Text edits set modified; flags do
not. Add/delete maintain User.comments. Deletion is restricted while
replies or other dependent records remain. Lists return IDs in B-tree
order; by_post includes all comments, by_parent only direct replies.

    beep_post_vote_set [-p port] post_id user_id created upvotes downvotes
    beep_post_vote_get [-p port] post_id user_id created|upvotes|downvotes
    beep_post_vote_delete [-p port] post_id user_id
    beep_post_vote_list [-p port] by_post|by_user id after limit

    beep_comment_vote_set [-p port] comment_id user_id created upvotes downvotes
    beep_comment_vote_get [-p port] comment_id user_id created|upvotes|downvotes
    beep_comment_vote_delete [-p port] comment_id user_id
    beep_comment_vote_list [-p port] by_comment|by_user id after limit

A vote is (1,0) or (0,1). Set inserts or replaces; created is preserved
on replacement. Repeating the same vote succeeds without changing it.
Delete removes a vote; a missing vote returns ENOENT. Set/delete
produce no stdout. List prints counterpart IDs in B-tree order.

All numeric arguments are decimal. Timestamps are supplied by the
caller. Add prints the assigned ID; get prints one field followed by a
newline; update has no stdout output. String fields are printed raw.

Exit codes: 0 success, 1 transport/other error, 2 invalid command-line
syntax, 3 duplicate key, 4 not found, 5 EAGAIN, and
6 invalid operation or value, 7 referenced record (EBUSY).
Diagnostics go to stderr. A transport
or output failure does not imply that a database operation rolled back.
The tools do not retry mutations automatically.

The supported get fields are the names of the public User getters
without the `user_` prefix. Update accepts name, nick, email, deleted,
cannot_log_in_until, cannot_post_until, cannot_moderate_until,
cannot_metamoderate_until, cannot_recommend_until, ghosted_until,
flags and modpoints. Delete removes a user physically, subject to the
existing foreign-key constraints. It has no stdout output.

The tools are built by `make` and exercised by `make check-beep`.

List prints one ID per line. Pass 0 as after for the first page, then
pass the last ID printed as after for the next page. Limit is 1 to 64.
An empty page succeeds with no stdout. Ordering follows the stored
B-tree keys (not necessarily numerical ID order); do not compute the
next key arithmetically. Each page is a separate transaction, not a
snapshot of the entire scan. The library returns full User records.
