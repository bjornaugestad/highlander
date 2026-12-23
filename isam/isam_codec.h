#ifndef ISAM_CODEC_H
#define ISAM_CODEC_H

#include "isam.h"
#include <assert.h>
#include <limits.h>
#include <sys/types.h>

_Static_assert(CHAR_BIT == 8, "ISAM requires eight-bit bytes");

static inline void isam_encode_uint(unsigned char *dest, size_t width,
    uint64_t value)
{
    assert(dest != NULL);
    assert(width == 2 || width == 4 || width == 8);
    assert(width != 2 || value <= UINT16_MAX);
    assert(width == 8 || value <= UINT32_MAX);

    for (size_t i = 0; i < width; i++) {
        dest[i] = (unsigned char)(value & UINT64_C(0xff));
        value >>= 8;
    }
}

static inline uint64_t isam_decode_uint(const unsigned char *src, size_t width)
{
    assert(src != NULL);
    assert(width == 2 || width == 4 || width == 8);

    uint64_t value = 0;
    for (size_t i = width; i > 0; i--)
        value = (value << 8) | src[i - 1];

    return value;
}

static inline int isam_all_zero(const unsigned char *src, size_t len)
{
    assert(src != NULL);
    assert(len > 0);

    for (size_t i = 0; i < len; i++) {
        if (src[i] != 0)
            return 0;
    }

    return 1;
}

static inline status_t isam_validate_record_len(uint64_t record_len)
{
    assert(record_len > 0);

    size_t slot_len;
    off_t slot_len_off;
    if (__builtin_add_overflow(record_len, 1, &slot_len) ||
        __builtin_add_overflow(record_len, 1, &slot_len_off) ||
        slot_len > (size_t)SSIZE_MAX)
        return fail(EOVERFLOW);

    return success;
}

#define ISAM_DEF_SIZE 416

/* One complete slot. Decode requires an unused destination ID. */
status_t isam_def_encode(const struct isam_schema *schema, uint32_t id,
    unsigned char *buf);
status_t isam_def_decode(struct isam_schema *schema, uint32_t id,
    const unsigned char *buf);

#endif
