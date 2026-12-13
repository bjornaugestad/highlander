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
    timestamp created;
    if (pos < 0 || argc - pos != 3
    || !cli_int64(argv[pos], &sub_id) || sub_id <= 0
    || !cli_int64(argv[pos + 1], &user_id) || user_id <= 0
    || !cli_int64(argv[pos + 2], &created)) {
        fprintf(stderr, "Usage: %s [-p port] sub_id user_id created\n",
            argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    Subscriber p = subscriber_new();
    if (p == NULL)
        return cli_close(clnt, "subscriber_new", ENOMEM);
    subscriber_set_created(p, created);
    errno = 0;
    status_t rc = subscriber_add(tcp_client_connection(clnt),
        sub_id, user_id, p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    subscriber_free(p);
    return cli_close(clnt, "subscriber_add", cause);
}
