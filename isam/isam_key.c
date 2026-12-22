#include "isam_key.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(CHAR_BIT == 8, "ISAM requires eight-bit bytes");

int isam_compare_bytes(const void *a, size_t alen, const void *b, size_t blen)
{
    assert(a != NULL && b != NULL);

    int result = memcmp(a, b, alen < blen ? alen : blen);
    if (result != 0)
        return (result > 0) - (result < 0);

    return (alen > blen) - (alen < blen);
}

status_t isam_compare_text(const struct isam_collation *p,
    const void *a, size_t alen, const void *b, size_t blen,
    bool descending, int *out_result)
{
    assert(p != NULL && p->compare != NULL);
    assert(a != NULL && b != NULL);
    assert(out_result != NULL);

    int result;
    if (!p->compare(p->context, a, alen, b, blen, &result))
        return failure;

    int sign = (result > 0) - (result < 0);
    *out_result = descending ? -sign : sign;
    return success;
}

static int compare_uint8(const void *a, const void *b)
{
    assert(a != NULL && b != NULL);

    uint8_t x;
    uint8_t y;
    memcpy(&x, a, sizeof x);
    memcpy(&y, b, sizeof y);
    return (x > y) - (x < y);
}

static int compare_uint16(const void *a, const void *b)
{
    assert(a != NULL && b != NULL);

    uint16_t x;
    uint16_t y;
    memcpy(&x, a, sizeof x);
    memcpy(&y, b, sizeof y);
    return (x > y) - (x < y);
}

static int compare_uint32(const void *a, const void *b)
{
    assert(a != NULL && b != NULL);

    uint32_t x;
    uint32_t y;
    memcpy(&x, a, sizeof x);
    memcpy(&y, b, sizeof y);
    return (x > y) - (x < y);
}

static int compare_uint64(const void *a, const void *b)
{
    assert(a != NULL && b != NULL);

    uint64_t x;
    uint64_t y;
    memcpy(&x, a, sizeof x);
    memcpy(&y, b, sizeof y);
    return (x > y) - (x < y);
}

static int compare_int8(const void *a, const void *b)
{
    assert(a != NULL && b != NULL);

    int8_t x;
    int8_t y;
    memcpy(&x, a, sizeof x);
    memcpy(&y, b, sizeof y);
    return (x > y) - (x < y);
}

static int compare_int16(const void *a, const void *b)
{
    assert(a != NULL && b != NULL);

    int16_t x;
    int16_t y;
    memcpy(&x, a, sizeof x);
    memcpy(&y, b, sizeof y);
    return (x > y) - (x < y);
}

static int compare_int32(const void *a, const void *b)
{
    assert(a != NULL && b != NULL);

    int32_t x;
    int32_t y;
    memcpy(&x, a, sizeof x);
    memcpy(&y, b, sizeof y);
    return (x > y) - (x < y);
}

static int compare_int64(const void *a, const void *b)
{
    assert(a != NULL && b != NULL);

    int64_t x;
    int64_t y;
    memcpy(&x, a, sizeof x);
    memcpy(&y, b, sizeof y);
    return (x > y) - (x < y);
}

static int compare_integer(const struct isam_key_part *p,
    const void *a, const void *b)
{
    assert(p != NULL && a != NULL && b != NULL);
    assert(p->key_type == ISAM_KEY_UINT || p->key_type == ISAM_KEY_SINT);
    assert(p->part_len == 1 || p->part_len == 2 ||
        p->part_len == 4 || p->part_len == 8);
    assert(p->byte_order == ISAM_KEY_BIG_ENDIAN ||
        p->byte_order == ISAM_KEY_LITTLE_ENDIAN);

    unsigned char x[8];
    unsigned char y[8];
    if (p->part_len > sizeof x)
        abort();

    if (p->byte_order != ISAM_NATIVE_ORDER) {
        const unsigned char *left = a;
        const unsigned char *right = b;
        for (size_t i = 0; i < p->part_len; i++) {
            x[i] = left[p->part_len - 1 - i];
            y[i] = right[p->part_len - 1 - i];
        }
        a = x;
        b = y;
    }

    bool sign = p->key_type == ISAM_KEY_SINT;
    switch (p->part_len) {
    case 1:
        return sign ? compare_int8(a, b) : compare_uint8(a, b);
    case 2:
        return sign ? compare_int16(a, b) : compare_uint16(a, b);
    case 4:
        return sign ? compare_int32(a, b) : compare_uint32(a, b);
    case 8:
        return sign ? compare_int64(a, b) : compare_uint64(a, b);
    default:
        abort();
    }
}

int isam_key_part_compare(const struct isam_key_part *p,
    const void *a, const void *b)
{
    assert(p != NULL && p->part_len > 0);
    assert(a != NULL && b != NULL);

    const void *left = p->descending ? b : a;
    const void *right = p->descending ? a : b;
    if (p->key_type == ISAM_KEY_BYTES)
        return isam_compare_bytes(left, p->part_len, right, p->part_len);

    return compare_integer(p, left, right);
}

status_t isam_key_compare(const struct isam_index_def *p,
    const void *a, size_t alen, const void *b, size_t blen, int *out_result)
{
    assert(p != NULL);
    assert(a != NULL && b != NULL);
    assert(out_result != NULL);

    size_t len = isam_index_def_get_key_len(p);
    if (len == 0 || alen != len || blen != len)
        return fail(EINVAL);

    const unsigned char *left = a;
    const unsigned char *right = b;
    size_t nparts = isam_index_def_get_nparts(p);
    size_t offset = 0;
    for (size_t i = 0; i < nparts; i++) {
        const struct isam_key_part *part = isam_index_def_get_part(p, i);
        assert(offset < len && part->part_len <= len - offset);

        int result = isam_key_part_compare(part, left + offset, right + offset);
        if (result != 0) {
            *out_result = result;
            return success;
        }

        offset += part->part_len;
    }

    assert(offset == len);

    *out_result = 0;
    return success;
}
