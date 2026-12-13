#ifndef BEEP_USER_INTERNAL_H
#define BEEP_USER_INTERNAL_H

#include <beep_user.h>

struct user_tag {
    dbid_t id;
    name_t name;
    nick_t nick;
    email_t email;
    timestamp created;

    timestamp modified;
    timestamp deleted;
    uint64_t flags;

    timestamp cannot_log_in_until;
    timestamp cannot_post_until;
    timestamp cannot_moderate_until;
    timestamp cannot_metamoderate_until;
    timestamp ghosted_until;

    uint64_t posts;
    uint64_t comments;
    uint64_t post_upvotes;
    uint64_t post_downvotes;
    uint64_t comment_upvotes;
    uint64_t comment_downvotes;

    uint64_t moderations_fair;
    uint64_t moderations_unfair;
    uint64_t metamoderations_agreed;
    uint64_t metamoderations_disagreed;

    timestamp modpoints_expire;
    uint32_t modpoints;
};

#endif
