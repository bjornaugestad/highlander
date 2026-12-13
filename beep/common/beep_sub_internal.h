#ifndef BEEP_SUB_INTERNAL_H
#define BEEP_SUB_INTERNAL_H

#include <beep_sub.h>

// Records shared by the client and the database server. New record layouts
// are provisional until the database API is implemented. Do not send raw
// structs over the wire; cbuf defines the wire representation.
// Layout: primary key, foreign keys, numeric fields (widest first),
// then strings (shortest first). Keep related fields together.
struct sub_tag {
    dbid_t id;
    dbid_t creator_id;
    timestamp created;
    uint32_t flags;
    name_t name;
    text_t title;
    text_t description;
};

#endif
