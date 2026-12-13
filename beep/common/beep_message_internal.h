#ifndef BEEP_MESSAGE_INTERNAL_H
#define BEEP_MESSAGE_INTERNAL_H

#include <beep_message.h>

// parent_id is zero for a new conversation.
struct message_tag {
    dbid_t id;
    dbid_t sender_id;
    dbid_t recipient_id;
    dbid_t parent_id;
    timestamp created;
    timestamp read;
    uint64_t flags;
    text_t subject;
    text_t text;
};

#endif
