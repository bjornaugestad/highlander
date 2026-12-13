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
    dbid_t post_id, parent_id, user_id;
    timestamp created;
    if (pos < 0 || argc - pos != 5
    || !cli_int64(argv[pos], &post_id) || post_id <= 0
    || !cli_int64(argv[pos + 1], &user_id) || user_id <= 0
    || !cli_int64(argv[pos + 2], &parent_id) || parent_id < 0
    || !cli_int64(argv[pos + 3], &created)
    || strlen(argv[pos + 4]) > TEXT_MAX) {
        fprintf(stderr, "Usage: %s [-p port] post_id user_id parent_id created text\n", argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    Comment p = comment_new();
    if (p == NULL)
        return cli_close(clnt, "comment_new", ENOMEM);
    comment_set_post_id(p, post_id);
    comment_set_parent_id(p, parent_id);
    comment_set_user_id(p, user_id);
    comment_set_created(p, created);
    comment_set_text(p, argv[pos + 4]);
    errno = 0;
    status_t rc = comment_add(tcp_client_connection(clnt), p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    dbid_t id = comment_id(p);
    comment_free(p);
    int result = cli_close(clnt, "comment_add", cause);
    if (result != EXIT_SUCCESS)
        return result;
    printf("%" PRId64 "\n", id);
    return cli_output();
}
