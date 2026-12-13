#ifndef BEEP_MODERATOR_H
#define BEEP_MODERATOR_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct moderator_tag *Moderator;

// A list result contains the primary key as well as the record data.
struct moderator_entry {
    dbid_t sub_id;
    dbid_t user_id;
    timestamp created;
    uint32_t permissions;
};

Moderator moderator_new(void);
void moderator_free(Moderator p);
uint32_t moderator_size(void);
Moderator moderator_init(void *mem);
size_t moderator_size_t(Moderator p);

// Setters
void moderator_set_created(Moderator p, timestamp val);
void moderator_set_permissions(Moderator p, uint32_t val);

// Getters
timestamp moderator_created(Moderator p);
uint32_t moderator_permissions(Moderator p);

// Record serialization without request header or flush.
status_t moderator_write(Moderator p, connection conn);
status_t moderator_recv(Moderator p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
