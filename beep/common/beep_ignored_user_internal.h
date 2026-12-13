#ifndef BEEP_IGNORED_USER_INTERNAL_H
#define BEEP_IGNORED_USER_INTERNAL_H

#include <beep_ignored_user.h>

// Primary key: relation_key (ignored user, ignoring user).
struct ignored_user_tag {
    timestamp created;
    timestamp expires;
    uint64_t flags;
};

#endif
