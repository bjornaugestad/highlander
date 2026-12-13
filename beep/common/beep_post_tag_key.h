#ifndef BEEP_POST_TAG_KEY_H
#define BEEP_POST_TAG_KEY_H

#include <beep_datatypes.h>

struct post_tag_key {
    dbid_t post_id;
    dbid_t tag_id;
};

#endif
