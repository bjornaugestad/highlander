#ifndef BEEP_HANDLERS_MODERATOR_H
#define BEEP_HANDLERS_MODERATOR_H

#include <connection.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t moderator_handler(connection conn, uint16_t request);
status_t moderator_list_handler(connection conn, uint16_t request);

status_t moderator_update_handler(connection conn, uint16_t request);

#ifdef __cplusplus
}
#endif

#endif
