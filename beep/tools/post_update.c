#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "cli_common.h"

int main(int argc, char **argv)
{
    uint16_t port;
    int pos = cli_options(argc, argv, &port);
    dbid_t id;
    timestamp modified = 0;
    uint64_t set = 0, clear = 0;
    if (pos < 0 || argc - pos != 4
    || !cli_int64(argv[pos], &id) || id <= 0)
        goto usage;
    const char *field = argv[pos + 1];
    bool flags = strcmp(field, "flags") == 0;
    if (flags) {
        if (!cli_uint64(argv[pos + 2], &set) || set > UINT32_MAX
        || !cli_uint64(argv[pos + 3], &clear) || clear > UINT32_MAX)
            goto usage;
    } else if ((strcmp(field, "title") && strcmp(field, "url")
        && strcmp(field, "text")) || strlen(argv[pos + 2]) > TEXT_MAX
        || !cli_int64(argv[pos + 3], &modified))
        goto usage;
    tcp_client clnt = cli_connect(port);
    connection conn = tcp_client_connection(clnt);
    errno = 0;
    status_t rc;
    if (flags)
        rc = post_update_flags(conn, id, (uint32_t)set, (uint32_t)clear);
    else if (strcmp(field, "title") == 0)
        rc = post_update_title(conn, id, argv[pos + 2], modified);
    else if (strcmp(field, "url") == 0)
        rc = post_update_url(conn, id, argv[pos + 2], modified);
    else
        rc = post_update_text(conn, id, argv[pos + 2], modified);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    return cli_close(clnt, "post_update", cause);
usage:
    fprintf(stderr, "Usage: %s [-p port] id title|url|text value modified\n"
        "       %s [-p port] id flags set clear\n", argv[0], argv[0]);
    return CLI_USAGE;
}
