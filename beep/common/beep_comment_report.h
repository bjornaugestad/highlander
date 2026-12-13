#ifndef BEEP_COMMENT_REPORT_H
#define BEEP_COMMENT_REPORT_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct comment_report_tag *CommentReport;

CommentReport comment_report_new(void);
void comment_report_free(CommentReport p);
uint32_t comment_report_size(void);
CommentReport comment_report_init(void *mem);
size_t comment_report_size_t(CommentReport p);

// Setters
void comment_report_set_id(CommentReport p, dbid_t val);
void comment_report_set_comment_id(CommentReport p, dbid_t val);
void comment_report_set_sub_id(CommentReport p, dbid_t val);
void comment_report_set_reporter_id(CommentReport p, dbid_t val);
void comment_report_set_resolved_by(CommentReport p, dbid_t val);
void comment_report_set_created(CommentReport p, timestamp val);
void comment_report_set_resolved(CommentReport p, timestamp val);
void comment_report_set_reason(CommentReport p, uint32_t val);
void comment_report_set_resolution(CommentReport p, uint32_t val);
void comment_report_set_description(CommentReport p, const char *val);

// Getters
dbid_t comment_report_id(CommentReport p);
dbid_t comment_report_comment_id(CommentReport p);
dbid_t comment_report_sub_id(CommentReport p);
dbid_t comment_report_reporter_id(CommentReport p);
dbid_t comment_report_resolved_by(CommentReport p);
timestamp comment_report_created(CommentReport p);
timestamp comment_report_resolved(CommentReport p);
uint32_t comment_report_reason(CommentReport p);
uint32_t comment_report_resolution(CommentReport p);
const char *comment_report_description(CommentReport p);

// Record serialization without request header or flush.
status_t comment_report_write(CommentReport p, connection conn);
status_t comment_report_recv(CommentReport p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
