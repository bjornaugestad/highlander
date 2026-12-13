#ifndef BEEP_COMMENT_REPORT_INTERNAL_H
#define BEEP_COMMENT_REPORT_INTERNAL_H

#include <beep_comment_report.h>

// sub_id must match the target; resolved_by is zero until resolved.
struct comment_report_tag {
    dbid_t id;
    dbid_t comment_id;
    dbid_t sub_id;
    dbid_t reporter_id;
    dbid_t resolved_by;
    timestamp created;
    timestamp resolved;
    uint32_t reason;
    uint32_t resolution;
    text_t description;
};

#endif
