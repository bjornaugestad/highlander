#ifndef BEEP_POST_MEDIA_H
#define BEEP_POST_MEDIA_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct post_media_tag *PostMedia;

PostMedia post_media_new(void);
void post_media_free(PostMedia p);
uint32_t post_media_size(void);
PostMedia post_media_init(void *mem);
size_t post_media_size_t(PostMedia p);

// Setters
void post_media_set_position(PostMedia p, uint32_t val);
void post_media_set_caption(PostMedia p, const char *val);

// Getters
uint32_t post_media_position(PostMedia p);
const char *post_media_caption(PostMedia p);

// Record serialization without request header or flush.
status_t post_media_write(PostMedia p, connection conn);
status_t post_media_recv(PostMedia p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
