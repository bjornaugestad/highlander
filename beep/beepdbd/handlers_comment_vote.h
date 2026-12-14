#ifndef BEEP_HANDLERS_COMMENT_VOTE_H
#define BEEP_HANDLERS_COMMENT_VOTE_H

#include <connection.h>

#ifdef __cplusplus
extern "C" {
#endif

status_t comment_vote_handler(connection conn, uint16_t request);
status_t comment_vote_list_handler(connection conn, uint16_t request);

#ifdef __cplusplus
}
#endif

#endif
