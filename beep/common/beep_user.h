#ifndef BEEP_USER_H
#define BEEP_USER_H

#include <stdint.h>

#include <meta_common.h>
#include <connection.h>

#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct user_tag *User;

// Some user functions
User user_new(void);
void user_free(User p);
uint32_t user_size(void);
User user_init(void *mem);

// Setters
void user_set_id(User, dbid_t);
void user_set_recommended_by_user(User, dbid_t);
void user_set_name(User, const char *);
void user_set_nick(User, const char *);
void user_set_email(User, const char *);
void user_set_created(User, timestamp t);
void user_set_modified(User, timestamp);
void user_set_deleted(User, timestamp);
void user_set_flags(User, uint64_t);
void user_set_cannot_log_in_until(User, timestamp);
void user_set_cannot_post_until(User, timestamp);
void user_set_cannot_moderate_until(User, timestamp);
void user_set_cannot_metamoderate_until(User, timestamp);
void user_set_ghosted_until(User, timestamp);
void user_set_cannot_recommend_until(User, timestamp);
void user_set_posts(User, uint64_t);
void user_set_comments(User, uint64_t);
void user_set_post_upvotes(User, uint64_t);
void user_set_post_downvotes(User, uint64_t);
void user_set_comment_upvotes(User, uint64_t);
void user_set_comment_downvotes(User, uint64_t);
void user_set_moderations_fair(User, uint64_t);
void user_set_moderations_unfair(User, uint64_t);
void user_set_metamoderations_agreed(User, uint64_t);
void user_set_metamoderations_disagreed(User, uint64_t);
void user_set_modpoints_expire(User, timestamp);
void user_set_modpoints(User, uint32_t);

// Getters
dbid_t       user_id(User);
dbid_t       user_recommended_by_user(User);
const char * user_name(User);
const char * user_nick(User);
const char * user_email(User);
timestamp    user_created(User);
timestamp    user_modified(User);
timestamp    user_deleted(User);
uint64_t     user_flags(User);
timestamp    user_cannot_log_in_until(User);
timestamp    user_cannot_post_until(User);
timestamp    user_cannot_moderate_until(User);
timestamp    user_cannot_metamoderate_until(User);
timestamp    user_ghosted_until(User);
timestamp    user_cannot_recommend_until(User);
uint64_t     user_posts(User);
uint64_t     user_comments(User);
uint64_t     user_post_upvotes(User);
uint64_t     user_post_downvotes(User);
uint64_t     user_comment_upvotes(User);
uint64_t     user_comment_downvotes(User);
uint64_t     user_moderations_fair(User);
uint64_t     user_moderations_unfair(User);
uint64_t     user_metamoderations_agreed(User);
uint64_t     user_metamoderations_disagreed(User);
timestamp    user_modpoints_expire(User);
uint32_t     user_modpoints(User);

// serializing functions
size_t user_size_t(User);

// Dispatcher stuff and messages
status_t user_send(User, connection conn);
status_t user_recv(User, connection conn);

status_t user_del(User);
status_t user_get(name_t name, User);


#ifdef __cplusplus
}
#endif

#endif

