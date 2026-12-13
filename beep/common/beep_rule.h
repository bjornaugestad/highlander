#ifndef BEEP_RULE_H
#define BEEP_RULE_H

#include <meta_common.h>
#include <connection.h>
#include <beep_datatypes.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct rule_tag *Rule;

Rule rule_new(void);
void rule_free(Rule p);
uint32_t rule_size(void);
Rule rule_init(void *mem);
size_t rule_size_t(Rule p);

// Setters
void rule_set_id(Rule p, dbid_t val);
void rule_set_sub_id(Rule p, dbid_t val);
void rule_set_position(Rule p, uint32_t val);
void rule_set_text(Rule p, const char *val);

// Getters
dbid_t rule_id(Rule p);
dbid_t rule_sub_id(Rule p);
uint32_t rule_position(Rule p);
const char *rule_text(Rule p);

// Record serialization without request header or flush.
status_t rule_write(Rule p, connection conn);
status_t rule_recv(Rule p, connection conn);

#ifdef __cplusplus
}
#endif

#endif
