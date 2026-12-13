#ifndef BEEP_MEDIA_BLOB_INTERNAL_H
#define BEEP_MEDIA_BLOB_INTERNAL_H

#include <beep_media_blob.h>

// Shared physical content; bytes live in a local content-addressed store.
struct media_blob_tag {
    dbid_t id;
    timestamp created;
    uint64_t filesize;
    uint64_t references;
    uint64_t duration_ms;
    uint32_t width;
    uint32_t height;
    uint32_t type;
    uint32_t status;
    uint32_t flags;
    name_t mime_type;
    sha256_t sha256;
};

#endif
