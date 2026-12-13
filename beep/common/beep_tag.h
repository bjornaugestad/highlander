#ifndef BEEP_TAG_H
#define BEEP_TAG_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct tag_tag *Tag;

Tag tag_new(void);
void tag_free(Tag p);
uint32_t tag_size(void);
Tag tag_init(void *mem);
size_t tag_size_t(Tag p);

// Setters
void tag_set_id(Tag p, dbid_t val);
void tag_set_created(Tag p, timestamp val);
void tag_set_posts(Tag p, uint64_t val);
void tag_set_name(Tag p, const char *val);

// Getters
dbid_t tag_id(Tag p);
timestamp tag_created(Tag p);
uint64_t tag_posts(Tag p);
const char *tag_name(Tag p);

// Record serialization without request header or flush.
status_t tag_write(Tag p, connection conn);
status_t tag_recv(Tag p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
