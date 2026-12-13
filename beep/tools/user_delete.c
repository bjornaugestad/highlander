#include <errno.h>
#include <stdio.h>

#include "cli_common.h"

int main(int argc, char **argv)
{
    uint16_t port;
    int pos = cli_options(argc, argv, &port);
    dbid_t id;
    if (pos < 0 || argc - pos != 1
    || !cli_int64(argv[pos], &id) || id <= 0) {
        fprintf(stderr, "Usage: %s [-p port] id\n", argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    errno = 0;
    status_t rc = user_delete(tcp_client_connection(clnt), id);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    return cli_close(clnt, "user_delete", cause);
}
