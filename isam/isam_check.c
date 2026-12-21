#include "isam.h"
#include <errno.h>

status_t isam_check(const char *path)
{
    (void)path;
    return fail(ENOSYS);
}
