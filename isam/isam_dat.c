#include "isam_dat.h"
#include "isam_io.h"
#include <assert.h>
#include <limits.h>
#include <string.h>
#include <sys/types.h>

/* DAT-HEADER-1 in DESIGN.md. These are byte offsets, not struct offsets. */
enum {
    MAGIC_LEN = 8,
    VERSION_OFFSET = 8,
    HEADER_LEN_OFFSET = 12,
    RECORD_FORMAT_OFFSET = 16,
    RESERVED1_OFFSET = 20,
    MIN_LEN_OFFSET = 24,
    MAX_LEN_OFFSET = 32,
    RESERVED2_OFFSET = 40,
    FORMAT_VERSION = 1,
    RECORD_FORMAT_FIXED = 1
};

static const unsigned char magic[] = "HISAMDAT";

_Static_assert(sizeof magic - 1 == MAGIC_LEN, "Invalid data magic length");
_Static_assert(CHAR_BIT == 8, "ISAM requires eight-bit bytes");
_Static_assert(RESERVED2_OFFSET < ISAM_DAT_HEADER_LEN, "Invalid header layout");

static void encode_uint(unsigned char *dest, size_t width, uint64_t value)
{
    assert(dest != NULL);
    assert(width == 4 || width == 8);
    assert(width == 8 || value <= UINT32_MAX);

    for (size_t i = 0; i < width; i++) {
        dest[i] = (unsigned char)(value & UINT64_C(0xff));
        value >>= 8;
    }
}

static uint64_t decode_uint(const unsigned char *src, size_t width)
{
    assert(src != NULL);
    assert(width == 4 || width == 8);

    uint64_t value = 0;
    for (size_t i = width; i > 0; i--)
        value = (value << 8) | src[i - 1];

    return value;
}

static int all_zero(const unsigned char *src, size_t len)
{
    assert(src != NULL);
    assert(len > 0);

    for (size_t i = 0; i < len; i++) {
        if (src[i] != 0)
            return 0;
    }

    return 1;
}

static status_t validate_record_len(uint64_t record_len)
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

status_t isam_dat_header_encode(
    void *dest,
    size_t destsize,
    size_t record_len)
{
    assert(dest != NULL);
    assert(destsize >= ISAM_DAT_HEADER_LEN);
    assert(record_len > 0);

    (void)destsize;
    uint64_t disk_len;
    if (__builtin_add_overflow(record_len, 0, &disk_len))
        return fail(EOVERFLOW);

    if (!validate_record_len(disk_len))
        return failure;

    unsigned char *buf = dest;
    memset(buf, 0, ISAM_DAT_HEADER_LEN);
    memcpy(buf, magic, MAGIC_LEN);
    encode_uint(buf + VERSION_OFFSET, 4, FORMAT_VERSION);
    encode_uint(buf + HEADER_LEN_OFFSET, 4, ISAM_DAT_HEADER_LEN);
    encode_uint(buf + RECORD_FORMAT_OFFSET, 4, RECORD_FORMAT_FIXED);
    encode_uint(buf + MIN_LEN_OFFSET, 8, disk_len);
    encode_uint(buf + MAX_LEN_OFFSET, 8, disk_len);
    return success;
}

status_t isam_dat_header_decode(
    const void *src,
    size_t srclen,
    size_t *out_record_len)
{
    assert(src != NULL);
    assert(out_record_len != NULL);

    if (srclen < ISAM_DAT_HEADER_LEN)
        return fail(EIO);

    const unsigned char *buf = src;
    if (memcmp(buf, magic, MAGIC_LEN) != 0)
        return fail(EINVAL);

    if (decode_uint(buf + VERSION_OFFSET, 4) != FORMAT_VERSION)
        return fail(ENOTSUP);

    if (decode_uint(buf + HEADER_LEN_OFFSET, 4) != ISAM_DAT_HEADER_LEN)
        return fail(EIO);

    if (decode_uint(buf + RECORD_FORMAT_OFFSET, 4) != RECORD_FORMAT_FIXED)
        return fail(ENOTSUP);

    if (!all_zero(buf + RESERVED1_OFFSET, MIN_LEN_OFFSET - RESERVED1_OFFSET)
        || !all_zero(buf + RESERVED2_OFFSET,
            ISAM_DAT_HEADER_LEN - RESERVED2_OFFSET))
        return fail(EIO);

    uint64_t min_len = decode_uint(buf + MIN_LEN_OFFSET, 8);
    uint64_t max_len = decode_uint(buf + MAX_LEN_OFFSET, 8);
    if (min_len == 0 || min_len != max_len)
        return fail(EIO);

    if (!validate_record_len(min_len))
        return failure;

    *out_record_len = (size_t)min_len;
    return success;
}

status_t isam_dat_slot_count(
    off_t size,
    size_t record_len,
    uint64_t *out_nslots)
{
    assert(size >= 0);
    assert(record_len > 0);
    assert(out_nslots != NULL);

    off_t slot_len;
    if (__builtin_add_overflow(record_len, 1, &slot_len))
        return fail(EOVERFLOW);

    if (size < ISAM_DAT_HEADER_LEN ||
        (size - ISAM_DAT_HEADER_LEN) % slot_len != 0)
        return fail(EIO);

    uint64_t nslots;
    if (__builtin_add_overflow((size - ISAM_DAT_HEADER_LEN) / slot_len,
        0, &nslots))
        return fail(EOVERFLOW);

    *out_nslots = nslots;
    return success;
}

status_t isam_dat_read_metadata(
    const struct isam_io_ops *ops,
    int fd,
    size_t *out_record_len,
    uint64_t *out_nslots)
{
    assert(ops != NULL);
    assert(fd >= 0);
    assert(out_record_len != NULL);
    assert(out_nslots != NULL);

    unsigned char header[ISAM_DAT_HEADER_LEN];
    if (!isam_io_read_exact(ops, fd, 0, header, sizeof header))
        return failure;

    size_t record_len;
    if (!isam_dat_header_decode(header, sizeof header, &record_len))
        return failure;

    off_t size;
    if (!isam_io_get_size(ops, fd, &size))
        return failure;

    uint64_t nslots;
    if (!isam_dat_slot_count(size, record_len, &nslots))
        return failure;

    *out_record_len = record_len;
    *out_nslots = nslots;
    return success;
}
