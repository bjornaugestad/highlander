#ifndef BEEP_MODERATION_LOG_H
#define BEEP_MODERATION_LOG_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct moderation_log_tag *ModerationLog;

ModerationLog moderation_log_new(void);
void moderation_log_free(ModerationLog p);
uint32_t moderation_log_size(void);
ModerationLog moderation_log_init(void *mem);
size_t moderation_log_size_t(ModerationLog p);

// Setters
void moderation_log_set_id(ModerationLog p, dbid_t val);
void moderation_log_set_moderator_id(ModerationLog p, dbid_t val);
void moderation_log_set_user_id(ModerationLog p, dbid_t val);
void moderation_log_set_sub_id(ModerationLog p, dbid_t val);
void moderation_log_set_post_id(ModerationLog p, dbid_t val);
void moderation_log_set_comment_id(ModerationLog p, dbid_t val);
void moderation_log_set_created(ModerationLog p, timestamp val);
void moderation_log_set_expires(ModerationLog p, timestamp val);
void moderation_log_set_action(ModerationLog p, uint32_t val);
void moderation_log_set_reason(ModerationLog p, const char *val);

// Getters
dbid_t moderation_log_id(ModerationLog p);
dbid_t moderation_log_moderator_id(ModerationLog p);
dbid_t moderation_log_user_id(ModerationLog p);
dbid_t moderation_log_sub_id(ModerationLog p);
dbid_t moderation_log_post_id(ModerationLog p);
dbid_t moderation_log_comment_id(ModerationLog p);
timestamp moderation_log_created(ModerationLog p);
timestamp moderation_log_expires(ModerationLog p);
uint32_t moderation_log_action(ModerationLog p);
const char *moderation_log_reason(ModerationLog p);

// Record serialization without request header or flush.
status_t moderation_log_write(ModerationLog p, connection conn);
status_t moderation_log_recv(ModerationLog p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
