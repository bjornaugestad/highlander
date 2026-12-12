#ifndef BEEP_USER_INTERNAL_H
#define BEEP_USER_INTERNAL_H

#include <beep_user.h>

struct user_tag {
    dbid_t id;
    name_t name;
    nick_t nick;
    email_t email;
    timestamp created;
};

#endif
