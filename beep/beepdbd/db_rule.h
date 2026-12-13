#ifndef BEEP_DB_RULE_H
#define BEEP_DB_RULE_H

#include <bdb_server.h>
#include <beep_rule.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t bdb_rule_add(bdb_server srv, Rule p);
status_t bdb_rule_get_by_id(bdb_server srv, dbid_t id, Rule p);
status_t bdb_rule_change(bdb_server srv, uint16_t request, dbid_t id,
    const char *val, uint32_t position);
status_t bdb_rule_delete(bdb_server srv, dbid_t id);
status_t bdb_rule_list_by_sub(bdb_server srv, dbid_t sub_id, dbid_t after,
    Rule records, uint32_t limit, uint32_t *count);

#ifdef __cplusplus
}
#endif

#endif
