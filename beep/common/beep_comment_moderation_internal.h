#ifndef BEEP_COMMENT_MODERATION_INTERNAL_H
#define BEEP_COMMENT_MODERATION_INTERNAL_H

#include <beep_comment_moderation.h>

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

#endif
