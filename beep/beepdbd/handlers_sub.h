#ifndef BEEP_HANDLERS_SUB_H
#define BEEP_HANDLERS_SUB_H

#include <stdint.h>
#include <connection.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t sub_add_handler(connection conn, uint16_t request);
status_t sub_get_handler(connection conn, uint16_t request);
status_t sub_change_handler(connection conn, uint16_t request);
status_t sub_list_handler(connection conn, uint16_t request);

#ifdef __cplusplus
}
#endif

#endif
