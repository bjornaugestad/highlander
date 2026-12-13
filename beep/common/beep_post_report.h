#ifndef BEEP_POST_REPORT_H
#define BEEP_POST_REPORT_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct post_report_tag *PostReport;

PostReport post_report_new(void);
void post_report_free(PostReport p);
uint32_t post_report_size(void);
PostReport post_report_init(void *mem);
size_t post_report_size_t(PostReport p);

// Setters
void post_report_set_id(PostReport p, dbid_t val);
void post_report_set_post_id(PostReport p, dbid_t val);
void post_report_set_sub_id(PostReport p, dbid_t val);
void post_report_set_reporter_id(PostReport p, dbid_t val);
void post_report_set_resolved_by(PostReport p, dbid_t val);
void post_report_set_created(PostReport p, timestamp val);
void post_report_set_resolved(PostReport p, timestamp val);
void post_report_set_reason(PostReport p, uint32_t val);
void post_report_set_resolution(PostReport p, uint32_t val);
void post_report_set_description(PostReport p, const char *val);

// Getters
dbid_t post_report_id(PostReport p);
dbid_t post_report_post_id(PostReport p);
dbid_t post_report_sub_id(PostReport p);
dbid_t post_report_reporter_id(PostReport p);
dbid_t post_report_resolved_by(PostReport p);
timestamp post_report_created(PostReport p);
timestamp post_report_resolved(PostReport p);
uint32_t post_report_reason(PostReport p);
uint32_t post_report_resolution(PostReport p);
const char *post_report_description(PostReport p);

// Record serialization without request header or flush.
status_t post_report_write(PostReport p, connection conn);
status_t post_report_recv(PostReport p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
