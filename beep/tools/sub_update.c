#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "cli_common.h"

int main(int argc, char **argv)
{
    uint16_t port;
    int pos = cli_options(argc, argv, &port);
    dbid_t id;
    uint64_t set = 0, clear = 0;
    if (pos < 0 || argc - pos < 3
    ||  !cli_int64(argv[pos], &id) || id <= 0)
        goto usage;
    const char *field = argv[pos + 1];
    bool flags = strcmp(field, "flags") == 0;
    if (flags) {
        if (argc - pos != 4 || !cli_uint64(argv[pos + 2], &set)
        ||  !cli_uint64(argv[pos + 3], &clear)
        ||  set > UINT32_MAX || clear > UINT32_MAX)
            goto usage;
    } else if (argc - pos != 3 || (strcmp(field, "name") != 0
    &&  strcmp(field, "title") != 0 && strcmp(field, "description") != 0))
        goto usage;

    tcp_client clnt = cli_connect(port);
    connection conn = tcp_client_connection(clnt);
    const char *val = argv[pos + 2];
    status_t rc;
    if (flags)
        rc = sub_update_flags(conn, id, (uint32_t)set, (uint32_t)clear);
    else if (strcmp(field, "name") == 0)
        rc = sub_update_name(conn, id, val);
    else if (strcmp(field, "title") == 0)
        rc = sub_update_title(conn, id, val);
    else
        rc = sub_update_description(conn, id, val);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    return cli_close(clnt, "sub_update", cause);

usage:
    fprintf(stderr, "Usage: %s [-p port] id field value\n"
        "       %s [-p port] id flags set clear\n", argv[0], argv[0]);
    return CLI_USAGE;
}
