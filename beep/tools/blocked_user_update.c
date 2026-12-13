#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "cli_common.h"

int main(int argc, char **argv)
{
    uint16_t port;
    int pos = cli_options(argc, argv, &port);
    dbid_t sub_id, user_id;
    timestamp expires = 0;
    if (pos < 0 || argc - pos != 4
    || !cli_int64(argv[pos], &sub_id) || sub_id <= 0
    || !cli_int64(argv[pos + 1], &user_id) || user_id <= 0
    || (strcmp(argv[pos + 2], "expires") == 0
        ? !cli_int64(argv[pos + 3], &expires)
        : (strcmp(argv[pos + 2], "reason") != 0
           || strlen(argv[pos + 3]) > TEXT_MAX))) {
        fprintf(stderr, "Usage: %s [-p port] sub_id user_id"
            " expires|reason value\n", argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    connection conn = tcp_client_connection(clnt);
    errno = 0;
    status_t rc = strcmp(argv[pos + 2], "expires") == 0
        ? blocked_user_update_expires(conn, sub_id, user_id, expires)
        : blocked_user_update_reason(conn, sub_id, user_id, argv[pos + 3]);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    return cli_close(clnt, "blocked_user_update", cause);
}
