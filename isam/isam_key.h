#ifndef ISAM_KEY_H
#define ISAM_KEY_H

#include "isam.h"

/* Sum of all part lengths, zero for an empty definition. */
size_t isam_index_def_get_key_len(const struct isam_index_def *p);

/*
 * Copy raw parts in definition order. Source and destination must
 * not overlap. EINVAL for no parts or an incomplete selected range.
 * ENOBUFS for insufficient capacity. On failure dest is unchanged.
 */
status_t isam_key_extract(const struct isam_index_def *p,
    const void *src, size_t srclen, void *dest, size_t destsize);

#endif
