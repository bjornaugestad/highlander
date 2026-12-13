#ifndef BEEP_COMMENT_METAMODERATION_INTERNAL_H
#define BEEP_COMMENT_METAMODERATION_INTERNAL_H

#include <beep_comment_metamoderation.h>

struct comment_metamoderation_tag {
    dbid_t id;
    dbid_t moderation_id;
    dbid_t user_id;
    timestamp created;
    int32_t verdict;
};

#endif
