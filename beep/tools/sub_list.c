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
    dbid_t creator = 0, after;
    uint64_t limit;
    if (pos >= 0 && argc - pos == 4
    && strcmp(argv[pos], "by_creator") == 0) {
        if (!cli_int64(argv[pos + 1], &creator) || creator <= 0)
            pos = -1;
        else
            pos += 2;
    }
    if (pos < 0 || argc - pos != 2
    || !cli_int64(argv[pos], &after) || after < 0
    || !cli_uint64(argv[pos + 1], &limit) || limit == 0
    || limit > BEEP_SUB_PAGE_MAX) {
        fprintf(stderr, "Usage: %s [-p port] after limit\n"
            "       %s [-p port] by_creator id after limit\n",
            argv[0], argv[0]);
        return CLI_USAGE;
    }

    tcp_client clnt = cli_connect(port);
    Sub subs[BEEP_SUB_PAGE_MAX];
    uint32_t n = (uint32_t)limit, i = 0, count = 0;
    int cause = 0;
    while (i < n) {
        subs[i] = sub_new();
        if (subs[i] == NULL) {
            cause = ENOMEM;
            break;
        }
        i++;
    }
    if (cause == 0) {
        connection conn = tcp_client_connection(clnt);
        status_t rc = creator != 0
            ? sub_list_by_creator(conn, creator, after,
                subs, n, &count)
            : sub_list(conn, after, subs, n, &count);
        if (!rc)
            cause = errno != 0 ? errno : EIO;
    }
    int result = cli_close(clnt, "sub_list", cause);
    if (result == EXIT_SUCCESS) {
        for (uint32_t j = 0; j < count; j++)
            printf("%" PRId64 "\n", sub_id(subs[j]));
        result = cli_output();
    }
    while (i > 0)
        sub_free(subs[--i]);
    return result;
}
