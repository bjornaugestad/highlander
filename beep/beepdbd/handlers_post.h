#ifndef BEEP_HANDLERS_POST_H
#define BEEP_HANDLERS_POST_H

#include <connection.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t post_add_handler(connection conn, uint16_t request);
status_t post_get_handler(connection conn, uint16_t request);
status_t post_change_handler(connection conn, uint16_t request);
status_t post_list_handler(connection conn, uint16_t request);

#ifdef __cplusplus
}
#endif

#endif
