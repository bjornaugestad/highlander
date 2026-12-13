#ifndef BEEP_HANDLERS_RULE_H
#define BEEP_HANDLERS_RULE_H

#include <connection.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t rule_add_handler(connection conn, uint16_t request);
status_t rule_get_handler(connection conn, uint16_t request);
status_t rule_change_handler(connection conn, uint16_t request);
status_t rule_list_handler(connection conn, uint16_t request);

#ifdef __cplusplus
}
#endif

#endif
