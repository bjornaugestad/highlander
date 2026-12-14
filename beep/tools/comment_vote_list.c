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
    dbid_t id, after;
    uint64_t limit;
    if (pos < 0 || argc - pos != 4
    || (strcmp(argv[pos], "by_comment") != 0
        && strcmp(argv[pos], "by_user") != 0)
    || !cli_int64(argv[pos + 1], &id) || id <= 0
    || !cli_int64(argv[pos + 2], &after) || after < 0
    || !cli_uint64(argv[pos + 3], &limit) || limit == 0
    || limit > BEEP_VOTE_PAGE_MAX) {
        fprintf(stderr, "Usage: %s [-p port] by_comment|by_user id after limit\n",
            argv[0]);
        return CLI_USAGE;
    }
    bool by_comment = strcmp(argv[pos], "by_comment") == 0;
    tcp_client clnt = cli_connect(port);
    connection conn = tcp_client_connection(clnt);
    struct vote_entry entries[BEEP_VOTE_PAGE_MAX];
    uint32_t count = 0;
    errno = 0;
    status_t rc = by_comment
        ? comment_vote_list_by_comment(conn, id, after, entries,
            (uint32_t)limit, &count)
        : comment_vote_list_by_user(conn, id, after, entries,
            (uint32_t)limit, &count);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    int result = cli_close(clnt, "comment_vote_list", cause);
    if (result != EXIT_SUCCESS)
        return result;
    for (uint32_t i = 0; i < count; i++)
        printf("%" PRId64 "\n", by_comment ? entries[i].user_id
                                        : entries[i].object_id);
    return cli_output();
}
