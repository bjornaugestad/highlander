#ifndef BEEP_MEDIA_REVIEW_H
#define BEEP_MEDIA_REVIEW_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct media_review_tag *MediaReview;

MediaReview media_review_new(void);
void media_review_free(MediaReview p);
uint32_t media_review_size(void);
MediaReview media_review_init(void *mem);
size_t media_review_size_t(MediaReview p);

// Setters
void media_review_set_id(MediaReview p, dbid_t val);
void media_review_set_blob_id(MediaReview p, dbid_t val);
void media_review_set_reviewer_id(MediaReview p, dbid_t val);
void media_review_set_created(MediaReview p, timestamp val);
void media_review_set_verdict(MediaReview p, uint32_t val);
void media_review_set_reason(MediaReview p, const char *val);

// Getters
dbid_t media_review_id(MediaReview p);
dbid_t media_review_blob_id(MediaReview p);
dbid_t media_review_reviewer_id(MediaReview p);
timestamp media_review_created(MediaReview p);
uint32_t media_review_verdict(MediaReview p);
const char *media_review_reason(MediaReview p);

// Record serialization without request header or flush.
status_t media_review_write(MediaReview p, connection conn);
status_t media_review_recv(MediaReview p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
