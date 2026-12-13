#ifndef BEEP_NOTIFICATION_INTERNAL_H
#define BEEP_NOTIFICATION_INTERNAL_H

#include <beep_notification.h>

// actor_id and content references are optional (zero means absent).
struct notification_tag {
    dbid_t id;
    dbid_t user_id;
    dbid_t actor_id;
    dbid_t post_id;
    dbid_t comment_id;
    dbid_t message_id;
    timestamp created;
    timestamp read;
    uint32_t type;
};

#endif
