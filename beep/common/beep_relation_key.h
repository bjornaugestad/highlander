#ifndef BEEP_RELATION_KEY_H
#define BEEP_RELATION_KEY_H

#include <beep_datatypes.h>

// Composite primary keys, with the object ID first for prefix scans.
// Like existing User IDs, these use the host byte order on disk.
struct relation_key {
    dbid_t object_id;
    dbid_t user_id;
};

#endif
