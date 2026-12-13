#ifndef BEEP_HANDLERS_BLOCKED_USER_H
#define BEEP_HANDLERS_BLOCKED_USER_H

#include <connection.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t blocked_user_handler(connection conn, uint16_t request);
status_t blocked_user_list_handler(connection conn, uint16_t request);

status_t blocked_user_update_handler(connection conn, uint16_t request);

#ifdef __cplusplus
}
#endif

#endif
