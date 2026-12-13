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
    dbid_t owner, after;
    uint64_t limit;
    if (pos < 0 || argc - pos != 4
    || (strcmp(argv[pos], "by_sub") != 0
        && strcmp(argv[pos], "by_user") != 0)
    || !cli_int64(argv[pos + 1], &owner) || owner <= 0
    || !cli_int64(argv[pos + 2], &after) || after < 0
    || !cli_uint64(argv[pos + 3], &limit) || limit == 0
    || limit > BEEP_POST_PAGE_MAX) {
        fprintf(stderr, "Usage: %s [-p port] by_sub|by_user id after limit\n", argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    Post posts[BEEP_POST_PAGE_MAX];
    uint32_t n = (uint32_t)limit, i = 0, count = 0;
    int cause = 0;
    while (i < n) {
        posts[i] = post_new();
        if (posts[i] == NULL) {
            cause = ENOMEM;
            break;
        }
        i++;
    }
    if (cause == 0) {
        errno = 0;
        connection conn = tcp_client_connection(clnt);
        status_t rc = strcmp(argv[pos], "by_sub") == 0
            ? post_list_by_sub(conn, owner, after, posts, n, &count)
            : post_list_by_user(conn, owner, after, posts, n, &count);
        if (!rc)
            cause = errno != 0 ? errno : EIO;
    }
    int result = cli_close(clnt, "post_list", cause);
    if (result == EXIT_SUCCESS) {
        for (uint32_t j = 0; j < count; j++)
            printf("%" PRId64 "\n", post_id(posts[j]));
        result = cli_output();
    }
    while (i > 0)
        post_free(posts[--i]);
    return result;
}
