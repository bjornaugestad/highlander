#ifndef BEEP_POST_H
#define BEEP_POST_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct post_tag *Post;

Post post_new(void);
void post_free(Post p);
uint32_t post_size(void);
Post post_init(void *mem);
size_t post_size_t(Post p);

// Setters
void post_set_id(Post p, dbid_t val);
void post_set_user_id(Post p, dbid_t val);
void post_set_sub_id(Post p, dbid_t val);
void post_set_created(Post p, timestamp val);
void post_set_modified(Post p, timestamp val);
void post_set_upvotes(Post p, uint64_t val);
void post_set_downvotes(Post p, uint64_t val);
void post_set_positive_moderations(Post p, uint64_t val);
void post_set_negative_moderations(Post p, uint64_t val);
void post_set_flags(Post p, uint32_t val);
void post_set_title(Post p, const char *val);
void post_set_url(Post p, const char *val);
void post_set_text(Post p, const char *val);

// Getters
dbid_t post_id(Post p);
dbid_t post_user_id(Post p);
dbid_t post_sub_id(Post p);
timestamp post_created(Post p);
timestamp post_modified(Post p);
uint64_t post_upvotes(Post p);
uint64_t post_downvotes(Post p);
uint64_t post_positive_moderations(Post p);
uint64_t post_negative_moderations(Post p);
uint32_t post_flags(Post p);
const char *post_title(Post p);
const char *post_url(Post p);
const char *post_text(Post p);

// Record serialization without request header or flush.
status_t post_write(Post p, connection conn);
status_t post_recv(Post p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
