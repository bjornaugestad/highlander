#ifndef BEEP_COMMENT_METAMODERATION_H
#define BEEP_COMMENT_METAMODERATION_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct comment_metamoderation_tag *CommentMetamoderation;

CommentMetamoderation comment_metamoderation_new(void);
void comment_metamoderation_free(CommentMetamoderation p);
uint32_t comment_metamoderation_size(void);
CommentMetamoderation comment_metamoderation_init(void *mem);
size_t comment_metamoderation_size_t(CommentMetamoderation p);

// Setters
void comment_metamoderation_set_id(CommentMetamoderation p, dbid_t val);
void comment_metamoderation_set_moderation_id(CommentMetamoderation p,
    dbid_t val);
void comment_metamoderation_set_user_id(CommentMetamoderation p,
    dbid_t val);
void comment_metamoderation_set_created(CommentMetamoderation p,
    timestamp val);
void comment_metamoderation_set_verdict(CommentMetamoderation p,
    int32_t val);

// Getters
dbid_t comment_metamoderation_id(CommentMetamoderation p);
dbid_t comment_metamoderation_moderation_id(CommentMetamoderation p);
dbid_t comment_metamoderation_user_id(CommentMetamoderation p);
timestamp comment_metamoderation_created(CommentMetamoderation p);
int32_t comment_metamoderation_verdict(CommentMetamoderation p);

// Record serialization without request header or flush.
status_t comment_metamoderation_write(CommentMetamoderation p, connection conn);
status_t comment_metamoderation_recv(CommentMetamoderation p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
