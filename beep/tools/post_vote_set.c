#include <errno.h>
#include <stdio.h>

#include "cli_common.h"

int main(int argc, char **argv)
{
    uint16_t port;
    int pos = cli_options(argc, argv, &port);
    dbid_t post_id, user_id;
    timestamp created;
    int64_t up, down;
    if (pos < 0 || argc - pos != 5
    || !cli_int64(argv[pos], &post_id) || post_id <= 0
    || !cli_int64(argv[pos + 1], &user_id) || user_id <= 0
    || !cli_int64(argv[pos + 2], &created)
    || !cli_int64(argv[pos + 3], &up) || up < INT32_MIN || up > INT32_MAX
    || !cli_int64(argv[pos + 4], &down) || down < INT32_MIN || down > INT32_MAX) {
        fprintf(stderr, "Usage: %s [-p port] post_id user_id"
            " created upvotes downvotes\n", argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    Vote p = vote_new();
    if (p == NULL)
        return cli_close(clnt, "vote_new", ENOMEM);
    vote_set_created(p, created);
    vote_set_upvotes(p, (int32_t)up);
    vote_set_downvotes(p, (int32_t)down);
    errno = 0;
    status_t rc = post_vote_set(tcp_client_connection(clnt), post_id,
        user_id, p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    vote_free(p);
    return cli_close(clnt, "post_vote_set", cause);
}
