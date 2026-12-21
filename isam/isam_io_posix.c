#include "isam_io.h"
#include <assert.h>
#include <fcntl.h>
#include <limits.h>
#include <unistd.h>

static status_t posix_open(
    void *context,
    const char *path,
    enum isam_io_open_mode mode,
    uint64_t *out_file_id)
{
    assert(path != NULL);
    assert(*path != '\0');
    assert(mode == ISAM_IO_OPEN_EXISTING || mode == ISAM_IO_CREATE_NEW);
    assert(out_file_id != NULL);

    (void)context;
    int flags = O_RDWR | O_CLOEXEC;
    if (mode == ISAM_IO_CREATE_NEW)
        flags |= O_CREAT | O_EXCL;

    int fd = open(path, flags, 0600);
    if (fd == -1)
        return failure;

    *out_file_id = (uint64_t)fd;
    return success;
}

static status_t posix_close(void *context, uint64_t file_id)
{
    assert(file_id <= INT_MAX);

    (void)context;
    if (close((int)file_id) == -1)
        return failure;

    return success;
}

const struct isam_io_ops *isam_io_posix_ops(void)
{
    static const struct isam_io_ops ops = {
        .open = posix_open,
        .close = posix_close
    };
    return &ops;
}
