#ifndef BEEP_MODERATION_LOG_INTERNAL_H
#define BEEP_MODERATION_LOG_INTERNAL_H

#include <beep_moderation_log.h>

// Optional target IDs are zero; action defines the required target.
struct moderation_log_tag {
    dbid_t id;
    dbid_t moderator_id;
    dbid_t user_id;
    dbid_t sub_id;
    dbid_t post_id;
    dbid_t comment_id;
    timestamp created;
    timestamp expires;
    uint32_t action;
    text_t reason;
};

#endif
