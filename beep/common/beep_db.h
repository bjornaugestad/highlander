#ifndef BEEP_DB_H
#define BEEP_DB_H

#include <stddef.h>
#include <stdint.h>
#include <meta_common.h>
#include <tcp_client.h>

#include <beep_datatypes.h>

// Going old-school here, ditching flatcc, xdr, and what else.
// We can always change our minds later.
// Note that this file is the truth file!
// boa@20251122
//

// Records shared by the client and the database server. New record layouts
// are provisional until the database API is implemented. Do not send raw
// structs over the wire; cbuf defines the wire representation.
// Layout: primary key, foreign keys, numeric fields (widest first),
// then strings (shortest first). Keep related fields together.
struct sub_tag {
    dbid_t id;
    dbid_t creator_id;
    timestamp created;
    uint32_t flags;
    name_t name;
    text_t title;
    text_t description;
};

typedef struct post_tag {
    dbid_t id;
    dbid_t user_id;
    dbid_t sub_id;
    timestamp created;
    timestamp modified;
    uint64_t upvotes;
    uint64_t downvotes;
    uint64_t positive_moderations;
    uint64_t negative_moderations;
    uint32_t flags;
    text_t title;
    text_t url;
    text_t text;
} Post;

struct comment_tag {
    dbid_t id;
    dbid_t post_id;
    dbid_t parent_id;
    dbid_t user_id;
    timestamp created;
    timestamp modified;
    uint64_t upvotes;
    uint64_t downvotes;
    uint64_t positive_moderations;
    uint64_t negative_moderations;
    uint32_t flags;
    text_t text;
};

struct rule_tag {
    dbid_t id;
    dbid_t sub_id;
    uint32_t position;
    text_t text;
};

// Composite primary keys, with the object ID first for prefix scans.
// Like existing User IDs, these use the host byte order on disk.
struct relation_key {
    dbid_t object_id;
    dbid_t user_id;
};

struct moderator_tag {
    timestamp created;
    uint32_t permissions;
};

struct subscriber_tag {
    timestamp created;
};

struct blocked_user_tag {
    dbid_t moderator_id;
    timestamp created;
    timestamp expires;
    text_t reason;
};

struct vote_tag {
    timestamp created;
    int32_t upvotes, downvotes;
};

struct post_moderation_tag {
    dbid_t id;
    dbid_t post_id;
    dbid_t moderator_id;
    timestamp created;
    uint64_t fair;
    uint64_t unfair;
    int32_t score;
    uint32_t reason;
};

struct post_metamoderation_tag {
    dbid_t id;
    dbid_t moderation_id;
    dbid_t user_id;
    timestamp created;
    int32_t verdict;
};

// sub_id must match the target; resolved_by is zero until resolved.
struct post_report_tag {
    dbid_t id;
    dbid_t post_id;
    dbid_t sub_id;
    dbid_t reporter_id;
    dbid_t resolved_by;
    timestamp created;
    timestamp resolved;
    uint32_t reason;
    uint32_t resolution;
    text_t description;
};

// Primary key: relation_key (object_id, user_id).
struct saved_post_tag {
    timestamp created;
};

struct comment_moderation_tag {
    dbid_t id;
    dbid_t comment_id;
    dbid_t moderator_id;
    timestamp created;
    uint64_t fair;
    uint64_t unfair;
    int32_t score;
    uint32_t reason;
};

struct comment_metamoderation_tag {
    dbid_t id;
    dbid_t moderation_id;
    dbid_t user_id;
    timestamp created;
    int32_t verdict;
};

// sub_id must match the target; resolved_by is zero until resolved.
struct comment_report_tag {
    dbid_t id;
    dbid_t comment_id;
    dbid_t sub_id;
    dbid_t reporter_id;
    dbid_t resolved_by;
    timestamp created;
    timestamp resolved;
    uint32_t reason;
    uint32_t resolution;
    text_t description;
};

// Primary key: relation_key (object_id, user_id).
struct saved_comment_tag {
    timestamp created;
};

// Optional target IDs are zero; action defines the required target.
struct moderation_log_tag {
    dbid_t id;
    dbid_t moderator_id;
    dbid_t user_id;
    dbid_t sub_id;
    dbid_t post_id;
    dbid_t comment_id;
    timestamp created;
    timestamp expires;
    uint32_t action;
    text_t reason;
};

// Primary key: relation_key (ignored user, ignoring user).
struct ignored_user_tag {
    timestamp created;
    timestamp expires;
    uint64_t flags;
};

// parent_id is zero for a new conversation.
struct message_tag {
    dbid_t id;
    dbid_t sender_id;
    dbid_t recipient_id;
    dbid_t parent_id;
    timestamp created;
    timestamp read;
    uint64_t flags;
    text_t subject;
    text_t text;
};

// actor_id and content references are optional (zero means absent).
struct notification_tag {
    dbid_t id;
    dbid_t user_id;
    dbid_t actor_id;
    dbid_t post_id;
    dbid_t comment_id;
    dbid_t message_id;
    timestamp created;
    timestamp read;
    uint32_t type;
};

// So we have one Post, but what's many Posts?
// Array? Linked list? That's what we're trying to find out. If we lean into
// JSON syntax, we have something like [ Post{0,n} ] on the wire. When we
// read that in the client, we need to deal with n entries. We need a 
// container. list/dynamic array/realloc() array/. We care about clear code
// and good error handling, and reusability.

//int post_add(User, text_t text);
//int user_get_posts(User, Post);

#endif
