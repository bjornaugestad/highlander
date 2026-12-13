#ifndef BEEP_POST_MEDIA_INTERNAL_H
#define BEEP_POST_MEDIA_INTERNAL_H

#include <beep_post_media.h>

// Primary key: post_media_key (post_id, media_id).
struct post_media_tag {
    uint32_t position;
    text_t caption;
};

#endif
