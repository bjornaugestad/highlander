#ifndef BEEP_SAVED_POST_H
#define BEEP_SAVED_POST_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct saved_post_tag *SavedPost;

SavedPost saved_post_new(void);
void saved_post_free(SavedPost p);
uint32_t saved_post_size(void);
SavedPost saved_post_init(void *mem);
size_t saved_post_size_t(SavedPost p);

// Setters
void saved_post_set_created(SavedPost p, timestamp val);

// Getters
timestamp saved_post_created(SavedPost p);

// Record serialization without request header or flush.
status_t saved_post_write(SavedPost p, connection conn);
status_t saved_post_recv(SavedPost p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
