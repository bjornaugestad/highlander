#include "isam_idx.h"
#include "isam_codec.h"
#include <assert.h>
#include <string.h>

/* IDX-DICT-1 in DESIGN.md. */
enum {
    MAGIC_LEN = 8,
    VERSION_OFFSET = 8,
    PAGE_SIZE_OFFSET = 12,
    RECORD_LEN_OFFSET = 16,
    FREE_RECORD_HEAD_OFFSET = 24,
    FREE_PAGE_HEAD_OFFSET = 32,
    RESERVED_OFFSET = 40,
    FORMAT_VERSION = 1
};

static const unsigned char magic[] = "HISAMIDX";

_Static_assert(sizeof magic - 1 == MAGIC_LEN, "Invalid index magic length");
_Static_assert(RESERVED_OFFSET < ISAM_IDX_PAGE_SIZE, "Invalid dictionary layout");

/* Prove that the entire referenced page fits in off_t. Zero is allowed. */
static status_t validate_page_id(uint64_t page_id)
{
    off_t offset;
    off_t end;
    if (__builtin_mul_overflow(page_id, ISAM_IDX_PAGE_SIZE, &offset) ||
        __builtin_add_overflow(offset, ISAM_IDX_PAGE_SIZE, &end))
        return fail(EOVERFLOW);

    return success;
}

status_t isam_idx_header_encode(
    void *dest,
    size_t destsize,
    const struct isam_idx_header *header)
{
    assert(dest != NULL);
    assert(destsize >= ISAM_IDX_PAGE_SIZE);
    assert(header != NULL);
    assert(header->record_len > 0);
    assert(header->free_record_head == 0 ||
        header->free_record_head != header->free_page_head);

    (void)destsize;
    uint64_t disk_len;
    if (__builtin_add_overflow(header->record_len, 0, &disk_len))
        return fail(EOVERFLOW);

    if (!isam_validate_record_len(disk_len) ||
        !validate_page_id(header->free_record_head) ||
        !validate_page_id(header->free_page_head))
        return failure;

    unsigned char *buf = dest;
    memset(buf, 0, ISAM_IDX_PAGE_SIZE);
    memcpy(buf, magic, MAGIC_LEN);
    isam_encode_uint(buf + VERSION_OFFSET, 4, FORMAT_VERSION);
    isam_encode_uint(buf + PAGE_SIZE_OFFSET, 4, ISAM_IDX_PAGE_SIZE);
    isam_encode_uint(buf + RECORD_LEN_OFFSET, 8, disk_len);
    isam_encode_uint(buf + FREE_RECORD_HEAD_OFFSET, 8, header->free_record_head);
    isam_encode_uint(buf + FREE_PAGE_HEAD_OFFSET, 8, header->free_page_head);
    return success;
}

status_t isam_idx_header_decode(
    const void *src,
    size_t srclen,
    struct isam_idx_header *out_header)
{
    assert(src != NULL);
    assert(out_header != NULL);

    if (srclen < ISAM_IDX_PAGE_SIZE)
        return fail(EIO);

    const unsigned char *buf = src;
    if (memcmp(buf, magic, MAGIC_LEN) != 0)
        return fail(EINVAL);

    if (isam_decode_uint(buf + VERSION_OFFSET, 4) != FORMAT_VERSION)
        return fail(ENOTSUP);

    if (isam_decode_uint(buf + PAGE_SIZE_OFFSET, 4) != ISAM_IDX_PAGE_SIZE)
        return fail(EIO);

    if (!isam_all_zero(buf + RESERVED_OFFSET, ISAM_IDX_PAGE_SIZE - RESERVED_OFFSET))
        return fail(EIO);

    uint64_t record_len = isam_decode_uint(buf + RECORD_LEN_OFFSET, 8);
    uint64_t free_record_head = isam_decode_uint(buf + FREE_RECORD_HEAD_OFFSET, 8);
    uint64_t free_page_head = isam_decode_uint(buf + FREE_PAGE_HEAD_OFFSET, 8);
    if (record_len == 0 ||
        (free_record_head != 0 && free_record_head == free_page_head))
        return fail(EIO);

    if (!isam_validate_record_len(record_len) ||
        !validate_page_id(free_record_head) ||
        !validate_page_id(free_page_head))
        return failure;

    out_header->record_len = (size_t)record_len;
    out_header->free_record_head = free_record_head;
    out_header->free_page_head = free_page_head;
    return success;
}
