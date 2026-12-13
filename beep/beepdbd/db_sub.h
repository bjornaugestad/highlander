#ifndef BEEP_DB_SUB_H
#define BEEP_DB_SUB_H

#include <bdb_server.h>
#include <beep_sub.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t bdb_sub_add(bdb_server srv, Sub p);
status_t bdb_sub_get_by_id(bdb_server srv, dbid_t id, Sub p);
status_t bdb_sub_get_by_name(bdb_server srv, const char *name, Sub p);
status_t bdb_sub_change(bdb_server srv, uint16_t request, dbid_t id,
    const char *val, uint32_t set, uint32_t clear);
status_t bdb_sub_delete(bdb_server srv, dbid_t id);
// creator == 0 scans the primary DB, otherwise its secondary index.
// records is an array of limit struct sub_tag objects.
status_t bdb_sub_list(bdb_server srv, dbid_t creator, dbid_t after,
    Sub records, uint32_t limit, uint32_t *count);

#ifdef __cplusplus
}
#endif

#endif
