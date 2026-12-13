#ifndef BEEP_SAVED_COMMENT_INTERNAL_H
#define BEEP_SAVED_COMMENT_INTERNAL_H

#include <beep_saved_comment.h>

// Primary key: relation_key (object_id, user_id).
struct saved_comment_tag {
    timestamp created;
};

#endif
