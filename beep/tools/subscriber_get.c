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
    Subscriber p = subscriber_new();
    if (p == NULL)
        return cli_close(clnt, "subscriber_new", ENOMEM);
    errno = 0;
    status_t rc = subscriber_get(tcp_client_connection(clnt),
        sub_id, user_id, p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    timestamp created = subscriber_created(p);
    subscriber_free(p);
    int result = cli_close(clnt, "subscriber_get", cause);
    if (result != EXIT_SUCCESS)
        return result;
    printf("%" PRId64 "\n", created);
    return cli_output();
}
