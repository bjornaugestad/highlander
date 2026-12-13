#ifndef BEEP_MEDIA_BLOB_H
#define BEEP_MEDIA_BLOB_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct media_blob_tag *MediaBlob;

MediaBlob media_blob_new(void);
void media_blob_free(MediaBlob p);
uint32_t media_blob_size(void);
MediaBlob media_blob_init(void *mem);
size_t media_blob_size_t(MediaBlob p);

// Setters
void media_blob_set_id(MediaBlob p, dbid_t val);
void media_blob_set_created(MediaBlob p, timestamp val);
void media_blob_set_filesize(MediaBlob p, uint64_t val);
void media_blob_set_references(MediaBlob p, uint64_t val);
void media_blob_set_duration_ms(MediaBlob p, uint64_t val);
void media_blob_set_width(MediaBlob p, uint32_t val);
void media_blob_set_height(MediaBlob p, uint32_t val);
void media_blob_set_type(MediaBlob p, uint32_t val);
void media_blob_set_status(MediaBlob p, uint32_t val);
void media_blob_set_flags(MediaBlob p, uint32_t val);
void media_blob_set_mime_type(MediaBlob p, const char *val);
void media_blob_set_sha256(MediaBlob p, const char *val);

// Getters
dbid_t media_blob_id(MediaBlob p);
timestamp media_blob_created(MediaBlob p);
uint64_t media_blob_filesize(MediaBlob p);
uint64_t media_blob_references(MediaBlob p);
uint64_t media_blob_duration_ms(MediaBlob p);
uint32_t media_blob_width(MediaBlob p);
uint32_t media_blob_height(MediaBlob p);
uint32_t media_blob_type(MediaBlob p);
uint32_t media_blob_status(MediaBlob p);
uint32_t media_blob_flags(MediaBlob p);
const char *media_blob_mime_type(MediaBlob p);
const char *media_blob_sha256(MediaBlob p);

// Record serialization without request header or flush.
status_t media_blob_write(MediaBlob p, connection conn);
status_t media_blob_recv(MediaBlob p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
