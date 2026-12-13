#ifndef BEEP_MEDIA_SCAN_INTERNAL_H
#define BEEP_MEDIA_SCAN_INTERNAL_H

#include <beep_media_scan.h>

// Append-only analysis result; confidence in basis points (0..10000).
struct media_scan_tag {
    dbid_t id;
    dbid_t blob_id;
    timestamp created;
    uint32_t verdict;
    uint32_t confidence;
    name_t model;
    name_t model_version;
    text_t details;
};

#endif
