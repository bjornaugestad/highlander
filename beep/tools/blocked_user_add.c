#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "cli_common.h"

int main(int argc, char **argv)
{
    uint16_t port;
    int pos = cli_options(argc, argv, &port);
    dbid_t sub_id, user_id, moderator_id;
    timestamp created, expires;
    if (pos < 0 || argc - pos != 6
    || !cli_int64(argv[pos], &sub_id) || sub_id <= 0
    || !cli_int64(argv[pos + 1], &user_id) || user_id <= 0
    || !cli_int64(argv[pos + 2], &moderator_id) || moderator_id <= 0
    || !cli_int64(argv[pos + 3], &created)
    || !cli_int64(argv[pos + 4], &expires)
    || strlen(argv[pos + 5]) > TEXT_MAX) {
        fprintf(stderr, "Usage: %s [-p port] sub_id user_id moderator_id"
            " created expires reason\n", argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    BlockedUser p = blocked_user_new();
    if (p == NULL)
        return cli_close(clnt, "blocked_user_new", ENOMEM);
    blocked_user_set_moderator_id(p, moderator_id);
    blocked_user_set_created(p, created);
    blocked_user_set_expires(p, expires);
    blocked_user_set_reason(p, argv[pos + 5]);
    errno = 0;
    status_t rc = blocked_user_add(tcp_client_connection(clnt),
        sub_id, user_id, p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    blocked_user_free(p);
    return cli_close(clnt, "blocked_user_add", cause);
}
