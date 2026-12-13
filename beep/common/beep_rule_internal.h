#ifndef BEEP_RULE_INTERNAL_H
#define BEEP_RULE_INTERNAL_H

#include <beep_rule.h>

struct rule_tag {
    dbid_t id;
    dbid_t sub_id;
    uint32_t position;
    text_t text;
};

#endif
