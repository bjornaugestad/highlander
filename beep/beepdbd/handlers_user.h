#ifndef BEEP_HANDLERS_USER_H
#define BEEP_HANDLERS_USER_H

#include <stdint.h>
#include <connection.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t user_add_handler(connection conn, uint16_t request);
status_t user_get_by_id_handler(connection conn, uint16_t request);
status_t user_get_by_key_handler(connection conn, uint16_t request);
status_t user_delete_handler(connection conn, uint16_t request);
status_t user_list_handler(connection conn, uint16_t request);
status_t user_change_handler(connection conn, uint16_t request);

#ifdef __cplusplus
}
#endif

#endif
