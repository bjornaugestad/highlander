#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "isam.h"
#include "isam_bitset.h"
#include "isam_check_internal.h"
#include "isam_dat.h"
#include "isam_idx.h"
#include "isam_env_internal.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

static status_t check_slots(const struct isam_io_ops *ops, int fd,
    size_t record_len, uint64_t nslots, const struct isam_bitset *records,
    struct isam_check_error *error)
{
    assert(ops != NULL && fd >= 0 && record_len > 0);
    assert(error != NULL);

    off_t slot_len;
    if (__builtin_add_overflow(record_len, 1, &slot_len))
        return fail(EOVERFLOW);

    off_t offset = ISAM_DAT_PREFIX_LEN;
    for (uint64_t i = 0; i < nslots; i++) {
        error->record = i + 1;
        error->reason = "invalid slot state";
        unsigned char state;
        if (!isam_io_read_exact(ops, fd, offset, &state, sizeof state))
            return failure;

        if (state == ISAM_DAT_SLOT_DELETED) {
            if (records != NULL && !isam_bitset_has(records, i + 1)) {
                error->reason = "deleted record missing from free list";
                return fail(EIO);
            }
        } else if (state != ISAM_DAT_SLOT_LIVE)
            return fail(EIO);

        if (state == ISAM_DAT_SLOT_LIVE && records != NULL &&
            isam_bitset_has(records, i + 1)) {
            error->reason = "live record on free list";
            return fail(EIO);
        }

        /* Metadata validation guarantees that the end fits off_t. */
        offset += slot_len;
    }

    return success;
}

status_t isam_check_io(const struct isam_io_ops *ops, const char *path)
{
    assert(ops != NULL);
    assert(path != NULL);
    assert(*path != '\0');

    isam_error_begin(-1);
    int fd;
    if (!isam_io_open(ops, path, ISAM_IO_OPEN_READONLY, &fd))
        return isam_io_failure(ISAM_IO_OPEN, ISAM_COMPONENT_DAT);

    struct isam_schema *schema;
    uint64_t nslots;
    struct isam_check_error error;
    status_t result = isam_dat_read_metadata(ops, fd, &schema, &nslots);
    if (result) {
        size_t len = isam_schema_get_min_len(schema);
        isam_schema_free(schema);
        result = check_slots(ops, fd, len, nslots, NULL, &error);
    }

    if (result == failure) {
        int cause = errno;
        (void)isam_io_close(ops, fd);
        return fail(cause);
    }

    if (!isam_io_close(ops, fd))
        return isam_io_failure(ISAM_IO_CLOSE, ISAM_COMPONENT_DAT);

    return success;
}

status_t isam_check(struct isam_env *p, const char *path)
{
    assert(p != NULL);
    assert(path != NULL);
    assert(*path != '\0');

    return isam_env_result(p, isam_check_io(isam_env_get_io_ops(p), path));
}

static status_t check_index(const struct isam_io_ops *ops, int dat_fd,
    int idx_fd, const struct isam_schema *schema, uint64_t nslots,
    struct isam_check_error *error)
{
    assert(ops != NULL && dat_fd >= 0 && idx_fd >= 0);
    assert(schema != NULL && error != NULL);

    size_t len = isam_schema_get_min_len(schema);

    struct isam_idx_header header;
    uint64_t npages;
    error->suffix = ".idx";
    if (!isam_idx_read_metadata(ops, idx_fd, &header, &npages))
        return failure;

    if (len != header.record_len) {
        error->reason = "record length mismatch";
        return fail(EIO);
    }

    error->reason = "allocate record bitset";
    struct isam_bitset *records = isam_bitset_new(nslots);
    if (records == NULL)
        return failure;

    status_t result = isam_check_pages(ops, idx_fd, dat_fd, schema, &header, npages,
        nslots, records, error);
    if (result) {
        *error = (struct isam_check_error){".dat", "slot geometry", 0, 0};
        result = check_slots(ops, dat_fd, len, nslots, records, error);
    }

    int cause = errno;
    isam_bitset_free(records);
    if (!result)
        return fail(cause);

    return success;
}

static status_t check_components(const struct isam_io_ops *ops,
    int dat_fd, int idx_fd, struct isam_check_error *error)
{
    assert(ops != NULL && dat_fd >= 0 && idx_fd >= 0);
    assert(error != NULL);

    struct isam_schema *schema;
    uint64_t nslots;
    *error = (struct isam_check_error){".dat", "metadata or geometry", 0, 0};
    if (!isam_dat_read_metadata(ops, dat_fd, &schema, &nslots))
        return failure;

    status_t result = check_index(ops, dat_fd, idx_fd, schema, nslots, error);
    int cause = errno;
    isam_schema_free(schema);
    if (!result)
        return fail(cause);

    return success;
}

static status_t open_component(const struct isam_io_ops *ops,
    const char *base, const char *suffix, int *out_fd)
{
    assert(ops != NULL && base != NULL && *base != '\0');
    assert(suffix != NULL && out_fd != NULL);

    char *path;
    if (asprintf(&path, "%s%s", base, suffix) < 0)
        return failure;

    status_t result = isam_io_open(ops, path, ISAM_IO_OPEN_READONLY, out_fd);
    int cause = errno;
    free(path);
    if (!result)
        return fail(cause);

    return success;
}

status_t isam_check_pair(const struct isam_io_ops *ops, const char *base,
    struct isam_check_error *error)
{
    assert(ops != NULL && base != NULL && *base != '\0');
    assert(error != NULL);

    int dat_fd;
    *error = (struct isam_check_error){".dat", "open", 0, 0};
    if (!open_component(ops, base, ".dat", &dat_fd))
        return failure;

    int idx_fd;
    error->suffix = ".idx";
    if (!open_component(ops, base, ".idx", &idx_fd)) {
        int cause = errno;
        (void)isam_io_close(ops, dat_fd);
        return fail(cause);
    }

    status_t result = check_components(ops, dat_fd, idx_fd, error);
    int cause = errno;
    if (!isam_io_close(ops, idx_fd) && result) {
        cause = errno;
        *error = (struct isam_check_error){".idx", "close", 0, 0};
        result = failure;
    }

    if (!isam_io_close(ops, dat_fd) && result) {
        *error = (struct isam_check_error){".dat", "close", 0, 0};
        return failure;
    }

    if (!result)
        return fail(cause);

    return success;
}
