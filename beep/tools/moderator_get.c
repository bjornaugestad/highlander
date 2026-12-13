#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cli_common.h"

int main(int argc, char **argv)
{
    uint16_t port;
    int pos = cli_options(argc, argv, &port);
    dbid_t sub_id, user_id;
    if (pos < 0 || argc - pos != 3
    || !cli_int64(argv[pos], &sub_id) || sub_id <= 0
    || !cli_int64(argv[pos + 1], &user_id) || user_id <= 0
    || (strcmp(argv[pos + 2], "created") != 0
        && strcmp(argv[pos + 2], "permissions") != 0)) {
        fprintf(stderr, "Usage: %s [-p port] sub_id user_id created|permissions\n",
            argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    Moderator p = moderator_new();
    if (p == NULL)
        return cli_close(clnt, "moderator_new", ENOMEM);
    errno = 0;
    status_t rc = moderator_get(tcp_client_connection(clnt),
        sub_id, user_id, p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    timestamp created = moderator_created(p);
    uint32_t permissions = moderator_permissions(p);
    moderator_free(p);
    int result = cli_close(clnt, "moderator_get", cause);
    if (result != EXIT_SUCCESS)
        return result;
    if (strcmp(argv[pos + 2], "created") == 0)
        printf("%" PRId64 "\n", created);
    else
        printf("%" PRIu32 "\n", permissions);
    return cli_output();
}
