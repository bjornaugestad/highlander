#ifndef BEEPDB_CLIENT_H
#define BEEPDB_CLIENT_H

#include <beep_user.h>

// Returns the assigned id, or 0 on failure. Does not modify u.
// The caller owns conn and must discard it on failure; a failed
// exchange does not imply that the server rolled back the operation.
dbid_t user_add(connection conn, User u);

#endif
