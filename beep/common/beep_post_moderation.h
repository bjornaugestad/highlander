#ifndef BEEP_POST_MODERATION_H
#define BEEP_POST_MODERATION_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct post_moderation_tag *PostModeration;

PostModeration post_moderation_new(void);
void post_moderation_free(PostModeration p);
uint32_t post_moderation_size(void);
PostModeration post_moderation_init(void *mem);
size_t post_moderation_size_t(PostModeration p);

// Setters
void post_moderation_set_id(PostModeration p, dbid_t val);
void post_moderation_set_post_id(PostModeration p, dbid_t val);
void post_moderation_set_moderator_id(PostModeration p, dbid_t val);
void post_moderation_set_created(PostModeration p, timestamp val);
void post_moderation_set_fair(PostModeration p, uint64_t val);
void post_moderation_set_unfair(PostModeration p, uint64_t val);
void post_moderation_set_score(PostModeration p, int32_t val);
void post_moderation_set_reason(PostModeration p, uint32_t val);

// Getters
dbid_t post_moderation_id(PostModeration p);
dbid_t post_moderation_post_id(PostModeration p);
dbid_t post_moderation_moderator_id(PostModeration p);
timestamp post_moderation_created(PostModeration p);
uint64_t post_moderation_fair(PostModeration p);
uint64_t post_moderation_unfair(PostModeration p);
int32_t post_moderation_score(PostModeration p);
uint32_t post_moderation_reason(PostModeration p);

// Record serialization without request header or flush.
status_t post_moderation_write(PostModeration p, connection conn);
status_t post_moderation_recv(PostModeration p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
