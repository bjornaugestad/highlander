#ifndef BEEP_TAG_INTERNAL_H
#define BEEP_TAG_INTERNAL_H

#include <beep_tag.h>

struct tag_tag {
    dbid_t id;
    timestamp created;
    uint64_t posts;
    name_t name;
};

#endif
