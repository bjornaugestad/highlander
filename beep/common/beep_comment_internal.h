#ifndef BEEP_COMMENT_INTERNAL_H
#define BEEP_COMMENT_INTERNAL_H

#include <beep_comment.h>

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

#endif
