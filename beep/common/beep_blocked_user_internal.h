#ifndef BEEP_BLOCKED_USER_INTERNAL_H
#define BEEP_BLOCKED_USER_INTERNAL_H

#include <beep_blocked_user.h>

struct blocked_user_tag {
    dbid_t moderator_id;
    timestamp created;
    timestamp expires;
    text_t reason;
};

#endif
