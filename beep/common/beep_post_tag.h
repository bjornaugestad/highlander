#ifndef BEEP_POST_TAG_H
#define BEEP_POST_TAG_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct post_tag_tag *PostTag;

PostTag post_tag_new(void);
void post_tag_free(PostTag p);
uint32_t post_tag_size(void);
PostTag post_tag_init(void *mem);
size_t post_tag_size_t(PostTag p);

// Setters
void post_tag_set_created(PostTag p, timestamp val);

// Getters
timestamp post_tag_created(PostTag p);

// Record serialization without request header or flush.
status_t post_tag_write(PostTag p, connection conn);
status_t post_tag_recv(PostTag p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
