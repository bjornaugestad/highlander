#ifndef BEEP_POST_METAMODERATION_H
#define BEEP_POST_METAMODERATION_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct post_metamoderation_tag *PostMetamoderation;

PostMetamoderation post_metamoderation_new(void);
void post_metamoderation_free(PostMetamoderation p);
uint32_t post_metamoderation_size(void);
PostMetamoderation post_metamoderation_init(void *mem);
size_t post_metamoderation_size_t(PostMetamoderation p);

// Setters
void post_metamoderation_set_id(PostMetamoderation p, dbid_t val);
void post_metamoderation_set_moderation_id(PostMetamoderation p,
    dbid_t val);
void post_metamoderation_set_user_id(PostMetamoderation p, dbid_t val);
void post_metamoderation_set_created(PostMetamoderation p,
    timestamp val);
void post_metamoderation_set_verdict(PostMetamoderation p, int32_t val);

// Getters
dbid_t post_metamoderation_id(PostMetamoderation p);
dbid_t post_metamoderation_moderation_id(PostMetamoderation p);
dbid_t post_metamoderation_user_id(PostMetamoderation p);
timestamp post_metamoderation_created(PostMetamoderation p);
int32_t post_metamoderation_verdict(PostMetamoderation p);

// Record serialization without request header or flush.
status_t post_metamoderation_write(PostMetamoderation p, connection conn);
status_t post_metamoderation_recv(PostMetamoderation p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
