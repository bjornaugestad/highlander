#ifndef BEEP_SUBSCRIBER_H
#define BEEP_SUBSCRIBER_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct subscriber_tag *Subscriber;

// A list result contains the primary key as well as the record data.
struct subscriber_entry {
    dbid_t sub_id;
    dbid_t user_id;
    timestamp created;
};

Subscriber subscriber_new(void);
void subscriber_free(Subscriber p);
uint32_t subscriber_size(void);
Subscriber subscriber_init(void *mem);
size_t subscriber_size_t(Subscriber p);

// Setters
void subscriber_set_created(Subscriber p, timestamp val);

// Getters
timestamp subscriber_created(Subscriber p);

// Record serialization without request header or flush.
status_t subscriber_write(Subscriber p, connection conn);
status_t subscriber_recv(Subscriber p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
