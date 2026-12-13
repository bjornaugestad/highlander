#ifndef BEEP_POST_MODERATION_INTERNAL_H
#define BEEP_POST_MODERATION_INTERNAL_H

#include <beep_post_moderation.h>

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

#endif
