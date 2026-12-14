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
    dbid_t comment_id, user_id;
    if (pos < 0 || argc - pos != 3
    || !cli_int64(argv[pos], &comment_id) || comment_id <= 0
    || !cli_int64(argv[pos + 1], &user_id) || user_id <= 0
    || (strcmp(argv[pos + 2], "created") != 0
        && strcmp(argv[pos + 2], "upvotes") != 0
        && strcmp(argv[pos + 2], "downvotes") != 0)) {
        fprintf(stderr, "Usage: %s [-p port] comment_id user_id"
            " created|upvotes|downvotes\n", argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    Vote p = vote_new();
    if (p == NULL)
        return cli_close(clnt, "vote_new", ENOMEM);
    errno = 0;
    status_t rc = comment_vote_get(tcp_client_connection(clnt), comment_id,
        user_id, p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    int result = cli_close(clnt, "comment_vote_get", cause);
    if (result == EXIT_SUCCESS) {
        const char *field = argv[pos + 2];
        if (strcmp(field, "created") == 0)
            printf("%" PRId64 "\n", vote_created(p));
        else if (strcmp(field, "upvotes") == 0)
            printf("%" PRId32 "\n", vote_upvotes(p));
        else
            printf("%" PRId32 "\n", vote_downvotes(p));
        result = cli_output();
    }
    vote_free(p);
    return result;
}
