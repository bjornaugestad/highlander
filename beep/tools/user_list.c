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
    dbid_t recommender = 0, after;
    uint64_t limit;
    if (pos >= 0 && argc - pos == 4
    && strcmp(argv[pos], "recommended_by") == 0) {
        if (!cli_int64(argv[pos + 1], &recommender) || recommender <= 0)
            pos = -1;
        else
            pos += 2;
    }
    if (pos < 0 || argc - pos != 2
    || !cli_int64(argv[pos], &after) || after < 0
    || !cli_uint64(argv[pos + 1], &limit) || limit == 0
    || limit > BEEP_USER_PAGE_MAX) {
        fprintf(stderr, "Usage: %s [-p port] after limit\n"
            "       %s [-p port] recommended_by id after limit\n",
            argv[0], argv[0]);
        return CLI_USAGE;
    }

    tcp_client clnt = cli_connect(port);
    User users[BEEP_USER_PAGE_MAX];
    uint32_t n = (uint32_t)limit, i = 0, count;
    int cause = 0;
    while (i < n) {
        users[i] = user_new();
        if (users[i] == NULL) {
            cause = ENOMEM;
            break;
        }
        i++;
    }
    if (cause == 0) {
        connection conn = tcp_client_connection(clnt);
        status_t rc = recommender != 0
            ? user_list_recommended_by(conn, recommender, after,
                users, n, &count)
            : user_list(conn, after, users, n, &count);
        if (!rc)
            cause = errno != 0 ? errno : EIO;
    }
    int result = cli_close(clnt, "user_list", cause);
    if (result == EXIT_SUCCESS) {
        for (uint32_t j = 0; j < count; j++)
            printf("%" PRId64 "\n", user_id(users[j]));
        result = cli_output();
    }
    while (i > 0)
        user_free(users[--i]);
    return result;
}
