#ifndef BEEP_COMMENT_MEDIA_H
#define BEEP_COMMENT_MEDIA_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct comment_media_tag *CommentMedia;

CommentMedia comment_media_new(void);
void comment_media_free(CommentMedia p);
uint32_t comment_media_size(void);
CommentMedia comment_media_init(void *mem);
size_t comment_media_size_t(CommentMedia p);

// Setters
void comment_media_set_position(CommentMedia p, uint32_t val);
void comment_media_set_caption(CommentMedia p, const char *val);

// Getters
uint32_t comment_media_position(CommentMedia p);
const char *comment_media_caption(CommentMedia p);

// Record serialization without request header or flush.
status_t comment_media_write(CommentMedia p, connection conn);
status_t comment_media_recv(CommentMedia p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
