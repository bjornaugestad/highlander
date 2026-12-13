#ifndef BEEP_NOTIFICATION_H
#define BEEP_NOTIFICATION_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct notification_tag *Notification;

Notification notification_new(void);
void notification_free(Notification p);
uint32_t notification_size(void);
Notification notification_init(void *mem);
size_t notification_size_t(Notification p);

// Setters
void notification_set_id(Notification p, dbid_t val);
void notification_set_user_id(Notification p, dbid_t val);
void notification_set_actor_id(Notification p, dbid_t val);
void notification_set_post_id(Notification p, dbid_t val);
void notification_set_comment_id(Notification p, dbid_t val);
void notification_set_message_id(Notification p, dbid_t val);
void notification_set_created(Notification p, timestamp val);
void notification_set_read(Notification p, timestamp val);
void notification_set_type(Notification p, uint32_t val);

// Getters
dbid_t notification_id(Notification p);
dbid_t notification_user_id(Notification p);
dbid_t notification_actor_id(Notification p);
dbid_t notification_post_id(Notification p);
dbid_t notification_comment_id(Notification p);
dbid_t notification_message_id(Notification p);
timestamp notification_created(Notification p);
timestamp notification_read(Notification p);
uint32_t notification_type(Notification p);

// Record serialization without request header or flush.
status_t notification_write(Notification p, connection conn);
status_t notification_recv(Notification p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
