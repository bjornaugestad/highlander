#ifndef ISAM_KEY_H
#define ISAM_KEY_H

#include "isam.h"

#if !defined(__BYTE_ORDER__) || !defined(__ORDER_LITTLE_ENDIAN__) || \
    !defined(__ORDER_BIG_ENDIAN__)
#error "Compiler must identify the host byte order"
#elif __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define ISAM_NATIVE_ORDER ISAM_KEY_LITTLE_ENDIAN
#elif __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define ISAM_NATIVE_ORDER ISAM_KEY_BIG_ENDIAN
#else
#error "Unsupported integer byte order"
#endif

struct isam_index_def {
    enum isam_index_flags flags;
    size_t nparts;
    size_t key_len;
    struct isam_key_part parts[ISAM_MAX_KEY_PARTS];
};

/* Build a private comparison and extraction definition for a strict prefix. */
status_t isam_key_prefix(const struct isam_index_def *p, size_t len,
    struct isam_index_def *out);

status_t isam_schema_add_specs(struct isam_schema *p,
    const struct isam_index_spec *indexes);

/* Return -1, 0 or 1. Byte strings need no terminator. */
int isam_compare_bytes(const void *a, size_t alen, const void *b, size_t blen);

/* Borrowed context may be NULL. On success write a signed comparison
 * result. On failure set errno. Input spans need no terminator. */
struct isam_collation {
    status_t (*compare)(void *context, const void *a, size_t alen,
        const void *b, size_t blen, int *out_result);
    void *context;
};

/* Apply direction and return -1, 0 or 1 through out_result on success.
 * Leave out_result unchanged on failure. Both lengths count bytes. */
status_t isam_compare_text(const struct isam_collation *p,
    const void *a, size_t alen, const void *b, size_t blen,
    bool descending, int *out_result);

/* Both buffers contain part_len bytes for this validated part.
 * Apply the part direction. No record offset is added here. */
int isam_key_part_compare(const struct isam_key_part *p,
    const void *a, const void *b);

/* Sum of all part lengths, zero for an empty definition. */
size_t isam_index_def_get_key_len(const struct isam_index_def *p);

/*
 * Copy raw parts in definition order. Source and destination must
 * not overlap. EINVAL for no parts or an incomplete selected range.
 * ENOBUFS for insufficient capacity. On failure dest is unchanged.
 */
status_t isam_key_extract(const struct isam_index_def *p,
    const void *src, size_t srclen, void *dest, size_t destsize);

/* Compare complete extracted keys. On success store -1, 0 or 1.
 * An empty definition or a length mismatch returns EINVAL without
 * changing out_result. Equal keys may belong to different records. */
status_t isam_key_compare(const struct isam_index_def *p,
    const void *a, size_t alen, const void *b, size_t blen, int *out_result);

#endif
