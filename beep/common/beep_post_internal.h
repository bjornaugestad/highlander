#ifndef BEEP_POST_INTERNAL_H
#define BEEP_POST_INTERNAL_H

#include <beep_post.h>

struct post_tag {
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
};

#endif
