#include <assert.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cli_common.h"

static int print_field(Sub p, const char *field)
{
    assert(p != NULL);
    assert(field != NULL);
    if (strcmp(field, "id") == 0)
        printf("%" PRId64 "\n", sub_id(p));
    else if (strcmp(field, "creator_id") == 0)
        printf("%" PRId64 "\n", sub_creator_id(p));
    else if (strcmp(field, "created") == 0)
        printf("%" PRId64 "\n", sub_created(p));
    else if (strcmp(field, "flags") == 0)
        printf("%" PRIu32 "\n", sub_flags(p));
    else if (strcmp(field, "name") == 0)
        puts(sub_name(p));
    else if (strcmp(field, "title") == 0)
        puts(sub_title(p));
    else if (strcmp(field, "description") == 0)
        puts(sub_description(p));
    else
        return CLI_USAGE;
    return cli_output();
}

int main(int argc, char **argv)
{
    uint16_t port;
    int pos = cli_options(argc, argv, &port);
    dbid_t id = 0;
    bool by_name = pos >= 0 && argc - pos == 3
        && strcmp(argv[pos], "name") == 0;
    if (pos < 0 || (!by_name && (argc - pos != 2
    ||  !cli_int64(argv[pos], &id) || id <= 0))) {
        fprintf(stderr, "Usage: %s [-p port] id field\n"
            "       %s [-p port] name key field\n", argv[0], argv[0]);
        return CLI_USAGE;
    }
    const char *field = argv[argc - 1];
    tcp_client clnt = cli_connect(port);
    Sub p = sub_new();
    if (p == NULL)
        return cli_close(clnt, "sub_new", ENOMEM);
    connection conn = tcp_client_connection(clnt);
    status_t rc = by_name ? sub_get_by_name(conn, argv[pos + 1], p)
                          : sub_get_by_id(conn, id, p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    int result = cli_close(clnt, "sub_get", cause);
    if (result == EXIT_SUCCESS)
        result = print_field(p, field);
    if (result == CLI_USAGE)
        fprintf(stderr, "Unknown field: %s\n", field);
    sub_free(p);
    return result;
}
