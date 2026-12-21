#include "isam.h"
#include <assert.h>
#include <errno.h>
#include <sys/stat.h>

status_t isam_check(const char *path)
{
    assert(path != NULL);
    assert(*path != '\0');

    struct stat st;
    if (stat(path, &st) != 0)
        return fail(errno);
    return fail(ENOSYS);
}
