#ifndef BEEP_POST_TAG_INTERNAL_H
#define BEEP_POST_TAG_INTERNAL_H

#include <beep_post_tag.h>

// Primary key: post_tag_key (post_id, tag_id).
struct post_tag_tag {
    timestamp created;
};

#endif
