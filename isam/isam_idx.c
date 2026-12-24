#include "isam_idx.h"
#include "isam_codec.h"
#include <assert.h>
#include <string.h>

/* IDX-DICT-2 in DESIGN.md. */
enum {
    MAGIC_LEN = 8,
    VERSION_OFFSET = 8,
    PAGE_SIZE_OFFSET = 12,
    RECORD_LEN_OFFSET = 16,
    FREE_RECORD_HEAD_OFFSET = 24,
    FREE_PAGE_HEAD_OFFSET = 32,
    ROOTS_OFFSET = 40,
    RESERVED_OFFSET = ROOTS_OFFSET + ISAM_MAX_INDEXES * 8,
    FORMAT_VERSION = 2
};

static const unsigned char magic[] = "HISAMIDX";

_Static_assert(sizeof magic - 1 == MAGIC_LEN, "Invalid index magic length");
_Static_assert(RESERVED_OFFSET == 552, "Unexpected root array size");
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

static status_t validate_roots(const struct isam_idx_header *header)
{
    assert(header != NULL);

    for (size_t i = 0; i < ISAM_MAX_INDEXES; i++) {
        uint64_t root = header->roots[i];
        if (!root)
            continue;

        if (!validate_page_id(root))
            return failure;

        if (root == header->free_record_head || root == header->free_page_head)
            return fail(EIO);

        for (size_t j = 0; j < i; j++) {
            if (root == header->roots[j])
                return fail(EIO);
        }
    }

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
        !validate_page_id(header->free_page_head) || !validate_roots(header))
        return failure;

    unsigned char *buf = dest;
    memset(buf, 0, ISAM_IDX_PAGE_SIZE);
    memcpy(buf, magic, MAGIC_LEN);
    isam_encode_uint(buf + VERSION_OFFSET, 4, FORMAT_VERSION);
    isam_encode_uint(buf + PAGE_SIZE_OFFSET, 4, ISAM_IDX_PAGE_SIZE);
    isam_encode_uint(buf + RECORD_LEN_OFFSET, 8, disk_len);
    isam_encode_uint(buf + FREE_RECORD_HEAD_OFFSET, 8, header->free_record_head);
    isam_encode_uint(buf + FREE_PAGE_HEAD_OFFSET, 8, header->free_page_head);
    for (size_t i = 0; i < ISAM_MAX_INDEXES; i++)
        isam_encode_uint(buf + ROOTS_OFFSET + 8 * i, 8, header->roots[i]);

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

    struct isam_idx_header header = {
        .record_len = (size_t)record_len,
        .free_record_head = free_record_head,
        .free_page_head = free_page_head
    };
    for (size_t i = 0; i < ISAM_MAX_INDEXES; i++)
        header.roots[i] = isam_decode_uint(buf + ROOTS_OFFSET + 8 * i, 8);

    if (!validate_roots(&header))
        return failure;

    *out_header = header;
    return success;
}

status_t isam_idx_create(
    const struct isam_io_ops *ops,
    const char *path,
    size_t record_len)
{
    assert(ops != NULL);
    assert(path != NULL);
    assert(*path != '\0');
    assert(record_len > 0);

    struct isam_idx_header header = { .record_len = record_len };
    unsigned char bytes[ISAM_IDX_PAGE_SIZE];
    if (!isam_idx_header_encode(bytes, sizeof bytes, &header))
        return failure;

    int fd;
    if (!isam_io_open(ops, path, ISAM_IO_CREATE_NEW, &fd))
        return isam_io_failure(ISAM_IO_CREATE, ISAM_COMPONENT_IDX);

    isam_error_begin(fd);
    status_t result = isam_io_write_exact(ops, fd, 0, bytes, sizeof bytes);
    int cause = errno;
    if (!isam_io_close(ops, fd) && result == success) {
        isam_io_failure(ISAM_IO_CLOSE, ISAM_COMPONENT_IDX);
        result = failure;
        cause = errno;
    }

    if (result == failure) {
        (void)isam_io_unlink(ops, path);
        return fail(cause);
    }

    return success;
}

status_t isam_idx_read_metadata(
    const struct isam_io_ops *ops,
    int fd,
    struct isam_idx_header *out_header,
    uint64_t *out_npages)
{
    assert(ops != NULL);
    assert(fd >= 0);
    assert(out_header != NULL);
    assert(out_npages != NULL);

    unsigned char bytes[ISAM_IDX_PAGE_SIZE];
    if (!isam_io_read_exact(ops, fd, 0, bytes, sizeof bytes))
        return failure;

    struct isam_idx_header header;
    if (!isam_idx_header_decode(bytes, sizeof bytes, &header))
        return failure;

    off_t size;
    if (!isam_io_get_size(ops, fd, &size))
        return failure;

    if (size < ISAM_IDX_PAGE_SIZE || size % ISAM_IDX_PAGE_SIZE != 0)
        return fail(EIO);

    uint64_t npages;
    if (__builtin_add_overflow(size / ISAM_IDX_PAGE_SIZE, 0, &npages))
        return fail(EOVERFLOW);

    if (header.free_record_head >= npages || header.free_page_head >= npages)
        return fail(EIO);

    for (size_t i = 0; i < ISAM_MAX_INDEXES; i++) {
        if (header.roots[i] >= npages)
            return fail(EIO);
    }

    *out_header = header;
    *out_npages = npages;
    return success;
}

status_t isam_idx_open(
    const struct isam_io_ops *ops,
    const char *path,
    enum isam_io_open_mode mode,
    int *out_fd,
    struct isam_idx_header *out_header,
    uint64_t *out_npages)
{
    assert(ops != NULL);
    assert(path != NULL);
    assert(*path != '\0');
    assert(mode == ISAM_IO_OPEN_EXISTING || mode == ISAM_IO_OPEN_READONLY);
    assert(out_fd != NULL);
    assert(out_header != NULL);
    assert(out_npages != NULL);

    int fd;
    if (!isam_io_open(ops, path, mode, &fd))
        return failure;

    if (!isam_idx_read_metadata(ops, fd, out_header, out_npages)) {
        int cause = errno;
        (void)isam_io_close(ops, fd);
        return fail(cause);
    }

    *out_fd = fd;
    return success;
}
