#ifndef BEEP_HANDLERS_SUBSCRIBER_H
#define BEEP_HANDLERS_SUBSCRIBER_H

#include <connection.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t subscriber_handler(connection conn, uint16_t request);
status_t subscriber_list_handler(connection conn, uint16_t request);

#ifdef __cplusplus
}
#endif

#endif
