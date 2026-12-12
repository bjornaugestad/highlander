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
struct sub_tag {
    dbid_t id;
    name_t name;
    text_t title;
    text_t description;
    dbid_t creator_id;
    timestamp created;
    uint32_t flags;
};

typedef struct post_tag {
    dbid_t id;
    dbid_t user_id;
    text_t text;
    dbid_t sub_id;
    text_t title;
    text_t url;
    timestamp created;
    timestamp modified;
    uint32_t flags;
} Post;

struct comment_tag {
    dbid_t id;
    dbid_t post_id;
    dbid_t parent_id;
    dbid_t user_id;
    text_t text;
    timestamp created;
    timestamp modified;
    uint32_t flags;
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
    uint32_t permissions;
    timestamp created;
};

struct subscriber_tag {
    timestamp created;
};

struct blocked_user_tag {
    dbid_t moderator_id;
    text_t reason;
    timestamp created;
    timestamp expires;
};

struct vote_tag {
    int32_t upvotes, downvotes;
    timestamp created;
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
