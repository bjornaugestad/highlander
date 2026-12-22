#include "isam.h"
#include "isam_check_internal.h"
#include "isam_dat.h"
#include <assert.h>
#include <errno.h>
#include <string.h>

/* A deleted slot must contain no remaining application bytes. */
static status_t check_deleted(const struct isam_io_ops *ops, int fd,
    off_t offset, size_t record_len)
{
    assert(ops != NULL);
    assert(fd >= 0);
    assert(offset > ISAM_DAT_HEADER_LEN);
    assert(record_len > 0);

    const unsigned char zeros[4096] = {0};
    unsigned char bytes[sizeof zeros];
    while (record_len > 0) {
        size_t len = record_len < sizeof bytes ? record_len : sizeof bytes;
        if (!isam_io_read_exact(ops, fd, offset, bytes, len))
            return failure;

        if (memcmp(bytes, zeros, len) != 0)
            return fail(EIO);

        /* The validated slot bounds cover the entire payload. */
        offset += (off_t)len;
        record_len -= len;
    }

    return success;
}

static status_t check_data(const struct isam_io_ops *ops, int fd)
{
    assert(ops != NULL);
    assert(fd >= 0);

    size_t record_len;
    uint64_t nslots;
    if (!isam_dat_read_metadata(ops, fd, &record_len, &nslots))
        return failure;

    off_t slot_len;
    if (__builtin_add_overflow(record_len, 1, &slot_len))
        return fail(EOVERFLOW);

    off_t offset = ISAM_DAT_HEADER_LEN;
    for (uint64_t i = 0; i < nslots; i++) {
        unsigned char state;
        if (!isam_io_read_exact(ops, fd, offset, &state, sizeof state))
            return failure;

        if (state == ISAM_DAT_SLOT_DELETED) {
            if (!check_deleted(ops, fd, offset + 1, record_len))
                return failure;
        } else if (state != ISAM_DAT_SLOT_LIVE)
            return fail(EIO);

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

    int fd;
    if (!isam_io_open(ops, path, ISAM_IO_OPEN_READONLY, &fd))
        return failure;

    status_t result = check_data(ops, fd);
    if (result == failure) {
        int cause = errno;
        (void)isam_io_close(ops, fd);
        return fail(cause);
    }

    return isam_io_close(ops, fd);
}

status_t isam_check(const char *path)
{
    assert(path != NULL);
    assert(*path != '\0');

    return isam_check_io(isam_io_posix_ops(), path);
}
