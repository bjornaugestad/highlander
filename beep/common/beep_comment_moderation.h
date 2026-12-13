#ifndef BEEP_COMMENT_MODERATION_H
#define BEEP_COMMENT_MODERATION_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct comment_moderation_tag *CommentModeration;

CommentModeration comment_moderation_new(void);
void comment_moderation_free(CommentModeration p);
uint32_t comment_moderation_size(void);
CommentModeration comment_moderation_init(void *mem);
size_t comment_moderation_size_t(CommentModeration p);

// Setters
void comment_moderation_set_id(CommentModeration p, dbid_t val);
void comment_moderation_set_comment_id(CommentModeration p, dbid_t val);
void comment_moderation_set_moderator_id(CommentModeration p,
    dbid_t val);
void comment_moderation_set_created(CommentModeration p, timestamp val);
void comment_moderation_set_fair(CommentModeration p, uint64_t val);
void comment_moderation_set_unfair(CommentModeration p, uint64_t val);
void comment_moderation_set_score(CommentModeration p, int32_t val);
void comment_moderation_set_reason(CommentModeration p, uint32_t val);

// Getters
dbid_t comment_moderation_id(CommentModeration p);
dbid_t comment_moderation_comment_id(CommentModeration p);
dbid_t comment_moderation_moderator_id(CommentModeration p);
timestamp comment_moderation_created(CommentModeration p);
uint64_t comment_moderation_fair(CommentModeration p);
uint64_t comment_moderation_unfair(CommentModeration p);
int32_t comment_moderation_score(CommentModeration p);
uint32_t comment_moderation_reason(CommentModeration p);

// Record serialization without request header or flush.
status_t comment_moderation_write(CommentModeration p, connection conn);
status_t comment_moderation_recv(CommentModeration p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
