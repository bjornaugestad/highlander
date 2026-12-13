#ifndef BEEP_MEDIA_REVIEW_INTERNAL_H
#define BEEP_MEDIA_REVIEW_INTERNAL_H

#include <beep_media_review.h>

// Append-only manual review; not a publication decision by itself.
struct media_review_tag {
    dbid_t id;
    dbid_t blob_id;
    dbid_t reviewer_id;
    timestamp created;
    uint32_t verdict;
    text_t reason;
};

#endif
