#include "isam_dat.h"
#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include "isam_codec.h"
#include "isam_io.h"
#include <assert.h>
#include <limits.h>
#include <string.h>
#include <sys/types.h>

/* DAT-HEADER-3 in DESIGN.md. These are byte offsets, not struct offsets. */
enum {
    MAGIC_LEN = 8,
    VERSION_OFFSET = 8,
    HEADER_LEN_OFFSET = 12,
    RECORD_FORMAT_OFFSET = 16,
    RESERVED1_OFFSET = 20,
    MIN_LEN_OFFSET = 24,
    MAX_LEN_OFFSET = 32,
    LAST_ID_OFFSET = 40,
    COPY_OFFSET = 48,
    RESERVED2_OFFSET = 56,
    FORMAT_VERSION = 3,
    RECORD_FORMAT_FIXED = 1
};

static const unsigned char magic[] = "HISAMDAT";

_Static_assert(sizeof magic - 1 == MAGIC_LEN, "Invalid data magic length");
_Static_assert(COPY_OFFSET == LAST_ID_OFFSET + 8 &&
    RESERVED2_OFFSET == COPY_OFFSET + 8, "Invalid counter layout");
_Static_assert(RESERVED2_OFFSET < ISAM_DAT_HEADER_LEN, "Invalid header layout");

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

    if (!isam_validate_record_len(disk_len))
        return failure;

    unsigned char *buf = dest;
    memset(buf, 0, ISAM_DAT_HEADER_LEN);
    memcpy(buf, magic, MAGIC_LEN);
    isam_encode_uint(buf + VERSION_OFFSET, 4, FORMAT_VERSION);
    isam_encode_uint(buf + HEADER_LEN_OFFSET, 4, ISAM_DAT_HEADER_LEN);
    isam_encode_uint(buf + RECORD_FORMAT_OFFSET, 4, RECORD_FORMAT_FIXED);
    isam_encode_uint(buf + MIN_LEN_OFFSET, 8, disk_len);
    isam_encode_uint(buf + MAX_LEN_OFFSET, 8, disk_len);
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

    if (isam_decode_uint(buf + VERSION_OFFSET, 4) != FORMAT_VERSION)
        return fail(ENOTSUP);

    if (isam_decode_uint(buf + HEADER_LEN_OFFSET, 4) != ISAM_DAT_HEADER_LEN)
        return fail(EIO);

    if (isam_decode_uint(buf + RECORD_FORMAT_OFFSET, 4) != RECORD_FORMAT_FIXED)
        return fail(ENOTSUP);

    if (memcmp(buf + LAST_ID_OFFSET, buf + COPY_OFFSET, 8) != 0)
        return fail(EIO);

    if (!isam_all_zero(buf + RESERVED1_OFFSET, MIN_LEN_OFFSET - RESERVED1_OFFSET)
        || !isam_all_zero(buf + RESERVED2_OFFSET,
            ISAM_DAT_HEADER_LEN - RESERVED2_OFFSET))
        return fail(EIO);

    uint64_t min_len = isam_decode_uint(buf + MIN_LEN_OFFSET, 8);
    uint64_t max_len = isam_decode_uint(buf + MAX_LEN_OFFSET, 8);
    if (min_len == 0 || min_len != max_len)
        return fail(EIO);

    if (!isam_validate_record_len(min_len))
        return failure;

    *out_record_len = (size_t)min_len;
    return success;
}

status_t isam_dat_slot_offset(uint64_t id, size_t record_len, off_t *out_offset)
{
    assert(id > 0 && record_len > 0 && out_offset != NULL);

    off_t stride;
    off_t offset;
    if (__builtin_add_overflow(record_len, 1, &stride) ||
        __builtin_mul_overflow(id - 1, stride, &offset) ||
        __builtin_add_overflow(offset, ISAM_DAT_PREFIX_LEN, &offset))
        return fail(EOVERFLOW);

    *out_offset = offset;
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

    if (size < ISAM_DAT_PREFIX_LEN ||
        (size - ISAM_DAT_PREFIX_LEN) % slot_len != 0)
        return fail(EIO);

    uint64_t nslots;
    if (__builtin_add_overflow((size - ISAM_DAT_PREFIX_LEN) / slot_len,
        0, &nslots))
        return fail(EOVERFLOW);

    *out_nslots = nslots;
    return success;
}

enum {
    DEFINITIONS_END = ISAM_DAT_HEADER_LEN + ISAM_MAX_INDEXES * ISAM_DEF_SIZE
};

_Static_assert(DEFINITIONS_END == 26752 &&
    DEFINITIONS_END < ISAM_DAT_PREFIX_LEN, "DAT-HEADER-3 definitions");

static off_t definition_offset(uint32_t id)
{
    assert(id >= ISAM_INDEX_PRIMARY && id <= ISAM_MAX_INDEXES);

    return ISAM_DAT_HEADER_LEN + (id - 1) * ISAM_DEF_SIZE;
}

status_t isam_dat_write_definitions(const struct isam_io_ops *ops, int fd,
    const struct isam_schema *schema)
{
    assert(ops != NULL && fd >= 0 && schema != NULL);

    unsigned char buf[ISAM_DEF_SIZE];
    for (uint32_t id = ISAM_INDEX_PRIMARY; id <= ISAM_MAX_INDEXES; id++) {
        if (isam_schema_get_index(schema, id) == NULL)
            continue;

        if (!isam_def_encode(schema, id, buf))
            return failure;

        if (!isam_io_write_exact(ops, fd, definition_offset(id), buf, sizeof buf))
            return failure;
    }

    return success;
}

static status_t read_definitions(const struct isam_io_ops *ops, int fd,
    struct isam_schema *schema)
{
    assert(ops != NULL && fd >= 0 && schema != NULL);

    unsigned char buf[ISAM_DEF_SIZE];
    for (uint32_t id = ISAM_INDEX_PRIMARY; id <= ISAM_MAX_INDEXES; id++) {
        if (!isam_io_read_exact(ops, fd, definition_offset(id), buf, sizeof buf))
            return failure;

        if (!isam_def_decode(schema, id, buf))
            return failure;
    }

    return isam_dat_check_zero(ops, fd, DEFINITIONS_END,
        ISAM_DAT_PREFIX_LEN - DEFINITIONS_END);
}

status_t isam_dat_read_metadata(
    const struct isam_io_ops *ops,
    int fd,
    struct isam_schema **out_schema,
    uint64_t *out_nslots)
{
    assert(ops != NULL);
    assert(fd >= 0);
    assert(out_schema != NULL);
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

    struct isam_schema *schema = isam_schema_new(record_len, record_len);
    if (schema == NULL)
        return failure;

    if (!read_definitions(ops, fd, schema)) {
        int cause = errno;
        isam_schema_free(schema);
        return fail(cause);
    }

    *out_schema = schema;
    *out_nslots = nslots;
    return success;
}

status_t isam_dat_check_zero(const struct isam_io_ops *ops, int fd,
    off_t offset, size_t remaining)
{
    assert(ops != NULL);
    assert(fd >= 0);
    assert(offset >= ISAM_DAT_HEADER_LEN);
    assert(remaining > 0);

    unsigned char bytes[4096];
    while (remaining > 0) {
        size_t len = remaining < sizeof bytes ? remaining : sizeof bytes;
        if (!isam_io_read_exact(ops, fd, offset, bytes, len))
            return failure;

        if (!isam_all_zero(bytes, len))
            return fail(EIO);

        /* The caller validated the range against the file size. */
        offset += (off_t)len;
        remaining -= len;
    }

    return success;
}

/* Validate both copies before extending the shared reservation. */
static status_t read_last_id(const struct isam_file *p, uint64_t *out_id)
{
    assert(p != NULL && p->env != NULL && p->dat_fd >= 0);
    assert(out_id != NULL);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    unsigned char header[ISAM_DAT_HEADER_LEN];
    if (!isam_io_read_exact(ops, p->dat_fd, 0, header, sizeof header))
        return failure;

    size_t len;
    if (!isam_dat_header_decode(header, sizeof header, &len))
        return failure;

    if (len != p->record_len)
        return fail(EIO);

    uint64_t last = isam_decode_uint(header + LAST_ID_OFFSET, 8);
    if (last < p->shared->last_reserved)
        return fail(EIO);

    *out_id = last;
    return success;
}

static status_t write_last_id(struct isam_file *p, uint64_t id)
{
    assert(p != NULL && p->env != NULL && p->dat_fd >= 0);
    assert(id > 0);

    const struct isam_io_ops *ops = isam_env_get_io_ops(p->env);
    unsigned char buf[16];
    isam_encode_uint(buf, 8, id);
    memcpy(buf + 8, buf, 8);
    if (!isam_io_write_exact(ops, p->dat_fd, LAST_ID_OFFSET, buf, sizeof buf))
        return failure;

    return isam_io_sync(ops, p->dat_fd);
}

static status_t unique_id_locked(struct isam_file *p, uint64_t *out_id)
{
    assert(p != NULL && p->env != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(out_id != NULL);

    enum { UNIQUE_ID_BLOCK_SIZE = 16 };
    struct isam_shared_file *s = p->shared;
    assert(s != NULL && s->last_issued <= s->last_reserved);

    if (s->last_issued == s->last_reserved) {
        uint64_t last;
        if (!read_last_id(p, &last))
            return failure;

        if (last == UINT64_MAX)
            return fail(EOVERFLOW);

        uint64_t end = UINT64_MAX - last < UNIQUE_ID_BLOCK_SIZE
            ? UINT64_MAX : last + UNIQUE_ID_BLOCK_SIZE;
        if (!write_last_id(p, end))
            return failure;

        s->last_issued = last;
        s->last_reserved = end;
    }

    s->last_issued++;
    *out_id = s->last_issued;
    return success;
}

status_t isam_unique_id(struct isam_file *p, uint64_t *out_id)
{
    assert(p != NULL && p->env != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(out_id != NULL);

    if (!isam_file_write_lock(p))
        return failure;

    return isam_file_write_unlock(p, unique_id_locked(p, out_id));
}

static status_t set_unique_locked(struct isam_file *p, uint64_t first)
{
    assert(p != NULL && p->env != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(first > 0);

    struct isam_shared_file *s = p->shared;
    assert(s != NULL && s->last_issued <= s->last_reserved);

    uint64_t floor = first - 1;
    if (floor <= s->last_issued)
        return success;

    if (floor > s->last_reserved) {
        uint64_t last;
        if (!read_last_id(p, &last))
            return failure;

        if (floor <= last)
            return success;

        if (!write_last_id(p, floor))
            return failure;

        s->last_reserved = floor;
    }

    s->last_issued = floor;
    return success;
}

status_t isam_set_unique(struct isam_file *p, uint64_t first)
{
    assert(p != NULL && p->env != NULL);
    assert(p->dat_fd >= 0 && p->idx_fd >= 0);
    assert(first > 0);

    if (!isam_file_write_lock(p))
        return failure;

    return isam_file_write_unlock(p, set_unique_locked(p, first));
}
