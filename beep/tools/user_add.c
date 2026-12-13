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
    timestamp created;
    dbid_t recommender = 0;
    if (pos < 0 || (argc - pos != 4 && argc - pos != 5)
    || !cli_int64(argv[pos + 3], &created)
    || (argc - pos == 5
        && (!cli_int64(argv[pos + 4], &recommender) || recommender < 0))
    || strlen(argv[pos]) > NAME_MAX
    || strlen(argv[pos + 1]) > NICK_MAX
    || strlen(argv[pos + 2]) > EMAIL_MAX) {
        fprintf(stderr, "Usage: %s [-p port] name nick email created"
            " [recommended_by_user]\n", argv[0]);
        return CLI_USAGE;
    }

    tcp_client clnt = cli_connect(port);
    User u = user_new();
    if (u == NULL)
        return cli_close(clnt, "user_new", ENOMEM);
    user_set_name(u, argv[pos]);
    user_set_nick(u, argv[pos + 1]);
    user_set_email(u, argv[pos + 2]);
    user_set_created(u, created);
    user_set_recommended_by_user(u, recommender);

    errno = 0;
    status_t rc = user_add(tcp_client_connection(clnt), u);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    dbid_t id = user_id(u);
    user_free(u);
    int result = cli_close(clnt, "user_add", cause);
    if (result != EXIT_SUCCESS)
        return result;
    printf("%" PRId64 "\n", id);
    return cli_output();
}
