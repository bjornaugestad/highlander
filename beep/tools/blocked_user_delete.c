#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "cli_common.h"

int main(int argc, char **argv)
{
    uint16_t port;
    int pos = cli_options(argc, argv, &port);
    dbid_t sub_id, user_id;
    if (pos < 0 || argc - pos != 2
    || !cli_int64(argv[pos], &sub_id) || sub_id <= 0
    || !cli_int64(argv[pos + 1], &user_id) || user_id <= 0) {
        fprintf(stderr, "Usage: %s [-p port] sub_id user_id\n",
            argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    errno = 0;
    status_t rc = blocked_user_delete(tcp_client_connection(clnt),
        sub_id, user_id);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    return cli_close(clnt, "blocked_user_delete", cause);
}
