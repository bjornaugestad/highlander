#ifndef BEEP_MEDIA_SCAN_H
#define BEEP_MEDIA_SCAN_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct media_scan_tag *MediaScan;

MediaScan media_scan_new(void);
void media_scan_free(MediaScan p);
uint32_t media_scan_size(void);
MediaScan media_scan_init(void *mem);
size_t media_scan_size_t(MediaScan p);

// Setters
void media_scan_set_id(MediaScan p, dbid_t val);
void media_scan_set_blob_id(MediaScan p, dbid_t val);
void media_scan_set_created(MediaScan p, timestamp val);
void media_scan_set_verdict(MediaScan p, uint32_t val);
void media_scan_set_confidence(MediaScan p, uint32_t val);
void media_scan_set_model(MediaScan p, const char *val);
void media_scan_set_model_version(MediaScan p, const char *val);
void media_scan_set_details(MediaScan p, const char *val);

// Getters
dbid_t media_scan_id(MediaScan p);
dbid_t media_scan_blob_id(MediaScan p);
timestamp media_scan_created(MediaScan p);
uint32_t media_scan_verdict(MediaScan p);
uint32_t media_scan_confidence(MediaScan p);
const char *media_scan_model(MediaScan p);
const char *media_scan_model_version(MediaScan p);
const char *media_scan_details(MediaScan p);

// Record serialization without request header or flush.
status_t media_scan_write(MediaScan p, connection conn);
status_t media_scan_recv(MediaScan p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
