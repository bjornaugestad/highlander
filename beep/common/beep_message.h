#ifndef BEEP_MESSAGE_H
#define BEEP_MESSAGE_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct message_tag *Message;

Message message_new(void);
void message_free(Message p);
uint32_t message_size(void);
Message message_init(void *mem);
size_t message_size_t(Message p);

// Setters
void message_set_id(Message p, dbid_t val);
void message_set_sender_id(Message p, dbid_t val);
void message_set_recipient_id(Message p, dbid_t val);
void message_set_parent_id(Message p, dbid_t val);
void message_set_created(Message p, timestamp val);
void message_set_read(Message p, timestamp val);
void message_set_flags(Message p, uint64_t val);
void message_set_subject(Message p, const char *val);
void message_set_text(Message p, const char *val);

// Getters
dbid_t message_id(Message p);
dbid_t message_sender_id(Message p);
dbid_t message_recipient_id(Message p);
dbid_t message_parent_id(Message p);
timestamp message_created(Message p);
timestamp message_read(Message p);
uint64_t message_flags(Message p);
const char *message_subject(Message p);
const char *message_text(Message p);

// Record serialization without request header or flush.
status_t message_write(Message p, connection conn);
status_t message_recv(Message p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
