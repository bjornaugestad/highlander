#ifndef BEEP_MEDIA_INTERNAL_H
#define BEEP_MEDIA_INTERNAL_H

#include <beep_media.h>

// An individual upload; never a filesystem path supplied by a user.
struct media_tag {
    dbid_t id;
    dbid_t content_id;
    dbid_t user_id;
    timestamp created;
    uint64_t references;
    uint32_t flags;
    text_t filename;
};

#endif
