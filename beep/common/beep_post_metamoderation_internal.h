#ifndef BEEP_POST_METAMODERATION_INTERNAL_H
#define BEEP_POST_METAMODERATION_INTERNAL_H

#include <beep_post_metamoderation.h>

struct post_metamoderation_tag {
    dbid_t id;
    dbid_t moderation_id;
    dbid_t user_id;
    timestamp created;
    int32_t verdict;
};

#endif
