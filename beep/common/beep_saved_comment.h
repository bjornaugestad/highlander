#ifndef BEEP_SAVED_COMMENT_H
#define BEEP_SAVED_COMMENT_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct saved_comment_tag *SavedComment;

SavedComment saved_comment_new(void);
void saved_comment_free(SavedComment p);
uint32_t saved_comment_size(void);
SavedComment saved_comment_init(void *mem);
size_t saved_comment_size_t(SavedComment p);

// Setters
void saved_comment_set_created(SavedComment p, timestamp val);

// Getters
timestamp saved_comment_created(SavedComment p);

// Record serialization without request header or flush.
status_t saved_comment_write(SavedComment p, connection conn);
status_t saved_comment_recv(SavedComment p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
