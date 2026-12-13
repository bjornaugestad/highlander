#ifndef BEEP_HANDLERS_COMMENT_H
#define BEEP_HANDLERS_COMMENT_H

#include <connection.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t comment_add_handler(connection conn, uint16_t request);
status_t comment_get_handler(connection conn, uint16_t request);
status_t comment_change_handler(connection conn, uint16_t request);
status_t comment_list_handler(connection conn, uint16_t request);

#ifdef __cplusplus
}
#endif

#endif
