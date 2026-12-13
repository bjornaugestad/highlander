#ifndef BEEP_MEDIA_H
#define BEEP_MEDIA_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct media_tag *Media;

Media media_new(void);
void media_free(Media p);
uint32_t media_size(void);
Media media_init(void *mem);
size_t media_size_t(Media p);

// Setters
void media_set_id(Media p, dbid_t val);
void media_set_content_id(Media p, dbid_t val);
void media_set_user_id(Media p, dbid_t val);
void media_set_created(Media p, timestamp val);
void media_set_references(Media p, uint64_t val);
void media_set_flags(Media p, uint32_t val);
void media_set_filename(Media p, const char *val);

// Getters
dbid_t media_id(Media p);
dbid_t media_content_id(Media p);
dbid_t media_user_id(Media p);
timestamp media_created(Media p);
uint64_t media_references(Media p);
uint32_t media_flags(Media p);
const char *media_filename(Media p);

// Record serialization without request header or flush.
status_t media_write(Media p, connection conn);
status_t media_recv(Media p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
