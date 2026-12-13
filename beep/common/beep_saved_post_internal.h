#ifndef BEEP_SAVED_POST_INTERNAL_H
#define BEEP_SAVED_POST_INTERNAL_H

#include <beep_saved_post.h>

// Primary key: relation_key (object_id, user_id).
struct saved_post_tag {
    timestamp created;
};

#endif
