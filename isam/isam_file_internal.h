#ifndef ISAM_FILE_INTERNAL_H
#define ISAM_FILE_INTERNAL_H

#include "isam.h"

struct isam_file {
    struct isam_env *env;
    int fd;
    size_t record_len;
};

#endif
