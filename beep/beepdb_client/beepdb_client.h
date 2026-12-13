#ifndef BEEPDB_CLIENT_H
#define BEEPDB_CLIENT_H

#include <beep_user.h>

// On success, assigns a positive id to u and preserves errno.
// On failure, sets errno and leaves u unchanged.
// The caller supplies created.
// The caller owns conn and must discard it on failure; a failed
// exchange does not imply that the server rolled back the operation.
status_t user_add(connection conn, User u);

#endif
