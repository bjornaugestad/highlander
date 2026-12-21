#include "isam.h"
#include "isam_io.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef CHECK_ISAM
static void check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "%s\n", message);
        exit(EXIT_FAILURE);
    }
}

static void check_open_error(struct isam_env *env, const char *path,
    int expected)
{
    status_t result = isam_env_open(env, path);
    int cause = errno;
    check(result == failure, "expected environment open failure");
    check(cause == expected, "unexpected environment errno");
}

static void check_env(void)
{
    char directory[] = "./isam-env-XXXXXX";
    char filename[] = "./isam-file-XXXXXX";
    check(mkdtemp(directory) != NULL, "mkdtemp failed");
    int fd = mkstemp(filename);
    check(fd >= 0, "mkstemp failed");
    check(close(fd) == 0, "close failed");

    struct isam_env *first = isam_env_new();
    struct isam_env *second = isam_env_new();
    check(first != NULL, "first env is NULL");
    check(second != NULL && second != first, "invalid second env");
    check(isam_env_open(first, ".") == success, "open first env");
    check_open_error(second, filename, ENOTDIR);
    check(isam_env_open(second, directory) == success, "open second env");
    check(isam_env_close(second) == success, "close second env");
    check(rmdir(directory) == 0, "rmdir failed");
    check_open_error(second, directory, ENOENT);
    check(isam_env_open(second, ".") == success, "reopen second env");
    check(isam_env_close(second) == success, "close reopened env");
    isam_env_free(second);
    check(isam_env_close(first) == success, "close first env");
    isam_env_free(first);

    status_t result = isam_check(filename);
    check(result == failure && errno == ENOSYS, "existing check file");
    check(unlink(filename) == 0, "unlink failed");
    result = isam_check(filename);
    check(result == failure && errno == ENOENT, "missing check file");
    puts("ISAM environment lifecycle and path validation: OK");
    puts("ISAM check path validation: OK");
}

static void check_schema(void)
{
    struct isam_schema *p = isam_schema_new(32, 32);
    struct isam_schema *other = isam_schema_new(16, 128);
    check(p != NULL && other != NULL, "allocate schemas");
    check(p != other, "independent schemas");
    check(isam_schema_get_min_len(p) == 32, "fixed min length");
    check(isam_schema_get_max_len(p) == 32, "fixed max length");
    check(isam_schema_get_min_len(other) == 16, "variable min length");
    check(isam_schema_get_max_len(other) == 128, "variable max length");
    isam_schema_free(other);
    isam_schema_free(p);
    puts("ISAM schema lifecycle and record lengths: OK");
}

static void check_schema_indexes(void)
{
    struct isam_schema *p = isam_schema_new(32, 32);
    struct isam_schema *other = isam_schema_new(32, 32);
    check(p != NULL && other != NULL, "allocate index schemas");
    const struct isam_index_def *indexes[ISAM_MAX_INDEXES];

    for (size_t i = 0; i < ISAM_MAX_INDEXES; i++) {
        check(isam_schema_get_index(p, (uint32_t)i) == NULL,
            "empty index slot");
        check(isam_schema_get_index(other, (uint32_t)i) == NULL,
            "empty independent index slot");
    }

    for (size_t i = 0; i < ISAM_MAX_INDEXES; i++) {
        uint32_t flags = i % 2 == 0 ? ISAM_INDEX_UNIQUE :
            ISAM_INDEX_DUPLICATES;
        uint32_t id = ISAM_MAX_INDEXES;
        check(isam_schema_add_index(p, flags, &id) == success,
            "add index");
        check(id == i, "index ID");
        indexes[i] = isam_schema_get_index(p, id);
        check(indexes[i] != NULL, "index pointer");
        for (size_t j = 0; j < i; j++)
            check(indexes[i] != indexes[j], "distinct index pointers");

        check(isam_schema_get_index(p, (uint32_t)i) == indexes[i],
            "index lookup");
        check(isam_index_def_get_flags(indexes[i]) == flags, "index flags");
    }

    uint32_t id = ISAM_MAX_INDEXES;
    status_t result = isam_schema_add_index(p, ISAM_INDEX_UNIQUE, &id);
    check(result == failure && errno == ENOSPC, "index capacity");
    check(id == ISAM_MAX_INDEXES, "index ID changed on failure");

    for (size_t i = 0; i < ISAM_MAX_INDEXES; i++) {
        uint32_t flags = i % 2 == 0 ? ISAM_INDEX_UNIQUE :
            ISAM_INDEX_DUPLICATES;
        check(isam_schema_get_index(p, (uint32_t)i) == indexes[i],
            "stable index");
        check(isam_index_def_get_flags(indexes[i]) == flags,
            "stable index flags");
        check(isam_schema_get_index(other, (uint32_t)i) == NULL,
            "independent schema");
    }

    check(isam_schema_add_index(other, ISAM_INDEX_DUPLICATES,
        &id) == success, "add independent index");
    const struct isam_index_def *index = isam_schema_get_index(other, id);
    check(id == 0 && index != NULL && index != indexes[0],
        "independent index ID and pointer");
    check(isam_schema_get_index(other, 0) == index,
        "independent index lookup");
    isam_schema_free(p);
    check(isam_index_def_get_flags(index) == ISAM_INDEX_DUPLICATES,
        "independent index lifetime");
    isam_schema_free(other);
    puts("ISAM schema indexes and capacity: OK");
}

static void check_schema_index_parts(void)
{
    struct isam_schema *p = isam_schema_new(64, 128);
    check(p != NULL, "allocate key part schema");

    uint32_t id;
    uint32_t other_id;
    check(isam_schema_add_index(p, ISAM_INDEX_UNIQUE, &id) == success,
        "add composite index");
    check(isam_schema_add_index(p, ISAM_INDEX_DUPLICATES, &other_id)
        == success, "add second composite index");
    const struct isam_schema *schema = p;
    const struct isam_index_def *index = isam_schema_get_index(schema, id);
    const struct isam_index_def *other =
        isam_schema_get_index(schema, other_id);
    check(index != NULL && other != NULL, "get composite indexes");
    check(isam_index_def_get_nparts(index) == 0, "empty composite index");
    check(isam_index_def_get_nparts(other) == 0, "empty second index");

    const struct isam_key_part parts[] = {
        {0, 4, ISAM_KEY_UINT},
        {4, 5, ISAM_KEY_BYTES},
        {9, 8, ISAM_KEY_SINT},
        {17, 2, ISAM_KEY_UINT},
        {19, 1, ISAM_KEY_SINT},
        {20, 1, ISAM_KEY_BYTES},
        {21, 1, ISAM_KEY_BYTES},
        {22, 1, ISAM_KEY_BYTES},
        {23, 1, ISAM_KEY_BYTES},
        {24, 1, ISAM_KEY_BYTES},
        {25, 1, ISAM_KEY_BYTES},
        {26, 1, ISAM_KEY_BYTES},
        {27, 1, ISAM_KEY_BYTES},
        {28, 1, ISAM_KEY_BYTES},
        {29, 1, ISAM_KEY_BYTES},
        {63, 1, ISAM_KEY_BYTES}
    };
    check(sizeof parts / sizeof parts[0] == ISAM_MAX_KEY_PARTS,
        "key part fixture size");
    const struct isam_key_part *first = NULL;
    for (size_t i = 0; i < ISAM_MAX_KEY_PARTS; i++) {
        check(isam_schema_add_index_part(p, id, parts[i].record_offset,
            parts[i].part_len, parts[i].key_type) == success,
            "append key part");
        check(isam_index_def_get_nparts(index) == i + 1, "key part count");
        const struct isam_key_part *part =
            isam_index_def_get_part(index, i);
        check(part != NULL, "get appended key part");
        if (i == 0)
            first = part;

        check(isam_index_def_get_part(index, 0) == first,
            "stable key part pointer");
    }

    status_t result = isam_schema_add_index_part(p, id, 0, 4,
        ISAM_KEY_UINT);
    check(result == failure && errno == ENOSPC, "key part capacity");
    check(isam_index_def_get_nparts(index) == ISAM_MAX_KEY_PARTS,
        "key part count unchanged on failure");
    for (size_t i = 0; i < ISAM_MAX_KEY_PARTS; i++) {
        const struct isam_key_part *part =
            isam_index_def_get_part(index, i);
        check(part != NULL, "get key part");
        check(part->record_offset == parts[i].record_offset,
            "key part offset");
        check(part->part_len == parts[i].part_len, "key part length");
        check(part->key_type == parts[i].key_type, "key part type");
    }

    check(isam_index_def_get_nparts(other) == 0, "independent key parts");
    check(isam_schema_add_index_part(p, other_id, 0, 64, ISAM_KEY_BYTES)
        == success, "key part spans minimum record");
    check(isam_index_def_get_nparts(other) == 1, "second key part count");
    const struct isam_key_part *part = isam_index_def_get_part(other, 0);
    check(part != NULL && part->record_offset == 0 && part->part_len == 64
        && part->key_type == ISAM_KEY_BYTES, "second key part");
    check(isam_index_def_get_nparts(index) == ISAM_MAX_KEY_PARTS,
        "first index unchanged");
    isam_schema_free(p);
    puts("ISAM composite key parts and capacity: OK");
}

struct io_fixture {
    unsigned char bytes[8];
    size_t transfer;
    int error;
    size_t calls;
    off_t file_size;
};

static status_t fixture_read_at(
    void *context,
    uint64_t file_id,
    off_t offset,
    void *dest,
    size_t destsize,
    size_t *out_nread)
{
    assert(context != NULL);
    assert(dest != NULL);
    assert(destsize > 0);
    assert(out_nread != NULL);

    struct io_fixture *p = context;
    check(file_id == UINT64_C(0x100000001), "read file ID");
    check(offset == INT64_C(0x200000002), "read offset");
    check(destsize == sizeof p->bytes, "read capacity");
    p->calls++;
    if (p->error != 0) {
        *out_nread = 0;
        return fail(p->error);
    }

    memcpy(dest, p->bytes, p->transfer);
    *out_nread = p->transfer;
    return success;
}

static status_t fixture_write_at(
    void *context,
    uint64_t file_id,
    off_t offset,
    const void *src,
    size_t srclen,
    size_t *out_nwritten)
{
    assert(context != NULL);
    assert(src != NULL);
    assert(srclen > 0);
    assert(out_nwritten != NULL);

    struct io_fixture *p = context;
    check(file_id == UINT64_C(0x100000001), "write file ID");
    check(offset == INT64_C(0x200000002), "write offset");
    check(srclen == sizeof p->bytes, "write length");
    p->calls++;
    if (p->error != 0) {
        *out_nwritten = 0;
        return fail(p->error);
    }

    memcpy(p->bytes, src, p->transfer);
    *out_nwritten = p->transfer;
    return success;
}

static status_t fixture_get_size(
    void *context,
    uint64_t file_id,
    off_t *out_size)
{
    assert(context != NULL);
    assert(out_size != NULL);

    struct io_fixture *p = context;
    check(file_id == UINT64_C(0x100000001), "size file ID");
    p->calls++;
    *out_size = p->file_size;
    if (p->error != 0)
        return fail(p->error);

    return success;
}

static status_t fixture_sync(void *context, uint64_t file_id)
{
    assert(context != NULL);

    struct io_fixture *p = context;
    check(file_id == UINT64_C(0x100000001), "sync file ID");
    p->calls++;
    if (p->error != 0)
        return fail(p->error);

    return success;
}

static void check_io(void)
{
    struct io_fixture fixture = {0};
    const struct isam_io_ops io = {
        .context = &fixture,
        .read_at = fixture_read_at,
        .write_at = fixture_write_at,
        .get_size = fixture_get_size,
        .sync = fixture_sync
    };
    const uint64_t file_id = UINT64_C(0x100000001);
    const off_t offset = INT64_C(0x200000002);
    const unsigned char src[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    unsigned char dest[8] = {0};
    size_t count = 0;

    fixture.transfer = sizeof src;
    check(isam_io_write_at(&io, file_id, offset, src, sizeof src, &count)
        == success, "full callback write");
    check(count == sizeof src && fixture.calls == 1, "full write count");
    check(memcmp(fixture.bytes, src, sizeof src) == 0, "written bytes");
    check(isam_io_read_at(&io, file_id, offset, dest, sizeof dest, &count)
        == success, "full callback read");
    check(count == sizeof dest && fixture.calls == 2, "full read count");
    check(memcmp(dest, src, sizeof dest) == 0, "read bytes");

    fixture.transfer = 3;
    memset(fixture.bytes, 0, sizeof fixture.bytes);
    check(isam_io_write_at(&io, file_id, offset, src, sizeof src, &count)
        == success, "short callback write");
    check(count == 3 && fixture.calls == 3, "short write count");
    check(memcmp(fixture.bytes, src, 3) == 0 && fixture.bytes[3] == 0,
        "short written bytes");
    memset(dest, 0, sizeof dest);
    check(isam_io_read_at(&io, file_id, offset, dest, sizeof dest, &count)
        == success, "short callback read");
    check(count == 3 && fixture.calls == 4, "short read count");
    check(memcmp(dest, src, 3) == 0 && dest[3] == 0, "short read bytes");

    fixture.transfer = 0;
    check(isam_io_read_at(&io, file_id, offset, dest, sizeof dest, &count)
        == success, "zero byte callback read");
    check(count == 0 && fixture.calls == 5, "zero read count");
    check(isam_io_write_at(&io, file_id, offset, src, sizeof src, &count)
        == success, "zero byte callback write");
    check(count == 0 && fixture.calls == 6, "zero write count");

    fixture.error = EINTR;
    count = 123;
    status_t result = isam_io_read_at(&io, file_id, offset, dest,
        sizeof dest, &count);
    check(result == failure && errno == EINTR, "read callback error");
    check(count == 123 && fixture.calls == 7, "failed read count");

    fixture.error = ENOSPC;
    result = isam_io_write_at(&io, file_id, offset, src, sizeof src,
        &count);
    check(result == failure && errno == ENOSPC, "write callback error");
    check(count == 123 && fixture.calls == 8, "failed write count");

    fixture.error = 0;
    fixture.file_size = INT64_C(0x200000004);
    off_t size = 0;
    check(isam_io_get_size(&io, file_id, &size) == success,
        "size callback");
    check(size == fixture.file_size && fixture.calls == 9,
        "size callback result");
    check(isam_io_sync(&io, file_id) == success && fixture.calls == 10,
        "sync callback");
    fixture.error = EIO;
    fixture.file_size = 0;
    result = isam_io_get_size(&io, file_id, &size);
    check(result == failure && errno == EIO, "size callback error");
    check(size == INT64_C(0x200000004) && fixture.calls == 11,
        "size unchanged on failure");
    result = isam_io_sync(&io, file_id);
    check(result == failure && errno == EIO && fixture.calls == 12,
        "sync callback error");
    puts("ISAM byte I/O callback contracts: OK");
}

static void check_posix_lifecycle(void)
{
    const struct isam_io_ops *p = isam_io_posix_ops();
    check(p != NULL, "POSIX backend");
    char directory[] = "./isam-io-XXXXXX";
    check(mkdtemp(directory) != NULL, "create io test directory");
    char path[sizeof directory + sizeof "/data"];
    int len = snprintf(path, sizeof path, "%s/data", directory);
    check(len > 0 && (size_t)len < sizeof path, "io test path");

    uint64_t id = UINT64_MAX;
    status_t result = isam_io_open(p, path, ISAM_IO_OPEN_EXISTING, &id);
    check(result == failure && errno == ENOENT, "open missing file");
    check(id == UINT64_MAX, "file ID unchanged after missing open");
    check(isam_io_open(p, path, ISAM_IO_CREATE_NEW, &id) == success,
        "create POSIX file");
    check(id <= INT_MAX, "POSIX descriptor token");
    int fd = (int)id;
    int flags = fcntl(fd, F_GETFD);
    check(flags >= 0 && (flags & FD_CLOEXEC) != 0, "close-on-exec");
    const unsigned char data[] = {1, 2, 3, 4};
    size_t count = 0;
    off_t size = -1;
    check(isam_io_get_size(p, id, &size) == success && size == 0,
        "empty file size");
    unsigned char dest[sizeof data] = {0};
    check(isam_io_read_at(p, id, 0, dest, sizeof dest, &count) == success
        && count == 0, "read empty file");
    check(isam_io_write_at(p, id, 0, data, sizeof data, &count) == success
        && count == sizeof data, "seed file");
    check(isam_io_get_size(p, id, &size) == success
        && size == (off_t)sizeof data, "file size after write");

    const off_t offset = INT64_C(0x100000011);
    const unsigned char tail[] = {5, 6, 7, 8};
    check(isam_io_write_at(p, id, offset, tail, sizeof tail, &count)
        == success && count == sizeof tail, "large offset write");
    const off_t end = offset + (off_t)sizeof tail;
    check(isam_io_get_size(p, id, &size) == success && size == end,
        "large file size");
    memset(dest, 0, sizeof dest);
    check(isam_io_read_at(p, id, offset + 2, dest, sizeof dest, &count)
        == success && count == 2, "short read at end of file");
    check(memcmp(dest, tail + 2, 2) == 0 && dest[2] == 0 && dest[3] == 0,
        "short read bytes");
    check(isam_io_read_at(p, id, end, dest, sizeof dest, &count)
        == success && count == 0, "read at end of file");
    check(lseek(fd, 0, SEEK_CUR) == 0, "positional I/O changed file offset");
    check(isam_io_sync(p, id) == success, "sync POSIX file");

    uint64_t other = UINT64_MAX;
    result = isam_io_open(p, path, ISAM_IO_CREATE_NEW, &other);
    check(result == failure && errno == EEXIST, "exclusive create");
    check(other == UINT64_MAX, "file ID unchanged after duplicate create");
    check(isam_io_open(p, path, ISAM_IO_OPEN_EXISTING, &other) == success,
        "open second handle");
    check(other != id && other <= INT_MAX, "distinct live file handles");
    check(isam_io_close(p, other) == success, "close second handle");
    check(isam_io_close(p, id) == success, "close created file");
    check(fcntl(fd, F_GETFD) == -1 && errno == EBADF, "descriptor closed");

    check(isam_io_open(p, path, ISAM_IO_OPEN_EXISTING, &id) == success,
        "reopen POSIX file");
    check(id <= INT_MAX, "reopened descriptor token");
    check(isam_io_get_size(p, id, &size) == success && size == end,
        "reopened file size");
    check(isam_io_read_at(p, id, 0, dest, sizeof dest, &count) == success
        && count == sizeof dest, "read reopened file");
    check(memcmp(dest, data, sizeof data) == 0, "reopened bytes");
    check(isam_io_read_at(p, id, offset, dest, sizeof dest, &count)
        == success && count == sizeof dest, "read reopened large offset");
    check(memcmp(dest, tail, sizeof tail) == 0, "reopened tail bytes");
    check(isam_io_close(p, id) == success, "close reopened file");
    check(unlink(path) == 0, "remove io test file");
    check(rmdir(directory) == 0, "remove io test directory");
    puts("ISAM POSIX file lifecycle and positional transfers: OK");
}

int main(void)
{
    check_env();
    check_schema();
    check_schema_indexes();
    check_schema_index_parts();
    check_io();
    check_posix_lifecycle();
    return EXIT_SUCCESS;
}
#endif
