#ifndef BEEP_VOTE_INTERNAL_H
#define BEEP_VOTE_INTERNAL_H

#include <beep_vote.h>

struct vote_tag {
    timestamp created;
    int32_t upvotes, downvotes;
};

#endif
