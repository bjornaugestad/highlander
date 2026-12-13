#ifndef BEEP_COMMENT_H
#define BEEP_COMMENT_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct comment_tag *Comment;

Comment comment_new(void);
void comment_free(Comment p);
uint32_t comment_size(void);
Comment comment_init(void *mem);
size_t comment_size_t(Comment p);

// Setters
void comment_set_id(Comment p, dbid_t val);
void comment_set_post_id(Comment p, dbid_t val);
void comment_set_parent_id(Comment p, dbid_t val);
void comment_set_user_id(Comment p, dbid_t val);
void comment_set_created(Comment p, timestamp val);
void comment_set_modified(Comment p, timestamp val);
void comment_set_upvotes(Comment p, uint64_t val);
void comment_set_downvotes(Comment p, uint64_t val);
void comment_set_positive_moderations(Comment p, uint64_t val);
void comment_set_negative_moderations(Comment p, uint64_t val);
void comment_set_flags(Comment p, uint32_t val);
void comment_set_text(Comment p, const char *val);

// Getters
dbid_t comment_id(Comment p);
dbid_t comment_post_id(Comment p);
dbid_t comment_parent_id(Comment p);
dbid_t comment_user_id(Comment p);
timestamp comment_created(Comment p);
timestamp comment_modified(Comment p);
uint64_t comment_upvotes(Comment p);
uint64_t comment_downvotes(Comment p);
uint64_t comment_positive_moderations(Comment p);
uint64_t comment_negative_moderations(Comment p);
uint32_t comment_flags(Comment p);
const char *comment_text(Comment p);

// Record serialization without request header or flush.
status_t comment_write(Comment p, connection conn);
status_t comment_recv(Comment p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
