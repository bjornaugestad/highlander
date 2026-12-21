#include "isam.h"
#include <assert.h>
#include <errno.h>

status_t isam_check(const char *path)
{
    assert(path != NULL);
    assert(*path != '\0');

    (void)path;
    return fail(ENOSYS);
}
