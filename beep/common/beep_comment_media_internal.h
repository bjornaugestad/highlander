#ifndef BEEP_COMMENT_MEDIA_INTERNAL_H
#define BEEP_COMMENT_MEDIA_INTERNAL_H

#include <beep_comment_media.h>

// Primary key: comment_media_key (comment_id, media_id).
struct comment_media_tag {
    uint32_t position;
    text_t caption;
};

#endif
