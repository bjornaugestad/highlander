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
    dbid_t id;
    uint64_t position = 0;
    if (pos < 0 || argc - pos != 3
    || !cli_int64(argv[pos], &id) || id <= 0
    || (strcmp(argv[pos + 1], "position") != 0
        && strcmp(argv[pos + 1], "text") != 0)
    || (strcmp(argv[pos + 1], "position") == 0
        && (!cli_uint64(argv[pos + 2], &position) || position > UINT32_MAX))
    || (strcmp(argv[pos + 1], "text") == 0
        && strlen(argv[pos + 2]) > TEXT_MAX)) {
        fprintf(stderr, "Usage: %s [-p port] id position|text value\n",
            argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    connection conn = tcp_client_connection(clnt);
    errno = 0;
    status_t rc = strcmp(argv[pos + 1], "position") == 0
        ? rule_update_position(conn, id, (uint32_t)position)
        : rule_update_text(conn, id, argv[pos + 2]);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    return cli_close(clnt, "rule_update", cause);
}
