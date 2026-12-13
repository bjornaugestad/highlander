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
        && strcmp(argv[pos + 2], "moderator_id") != 0
        && strcmp(argv[pos + 2], "expires") != 0
        && strcmp(argv[pos + 2], "reason") != 0)) {
        fprintf(stderr, "Usage: %s [-p port] sub_id user_id"
            " moderator_id|created|expires|reason\n", argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    BlockedUser p = blocked_user_new();
    if (p == NULL)
        return cli_close(clnt, "blocked_user_new", ENOMEM);
    errno = 0;
    status_t rc = blocked_user_get(tcp_client_connection(clnt),
        sub_id, user_id, p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    int result = cli_close(clnt, "blocked_user_get", cause);
    if (result == EXIT_SUCCESS) {
        const char *field = argv[pos + 2];
        if (strcmp(field, "created") == 0)
            printf("%" PRId64 "\n", blocked_user_created(p));
        else if (strcmp(field, "moderator_id") == 0)
            printf("%" PRId64 "\n", blocked_user_moderator_id(p));
        else if (strcmp(field, "expires") == 0)
            printf("%" PRId64 "\n", blocked_user_expires(p));
        else
            printf("%s\n", blocked_user_reason(p));
        result = cli_output();
    }
    blocked_user_free(p);
    return result;
}
