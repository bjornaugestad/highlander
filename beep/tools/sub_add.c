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
    dbid_t creator;
    timestamp created;
    if (pos < 0 || argc - pos != 5
    ||  !cli_int64(argv[pos], &creator) || creator <= 0
    ||  !cli_int64(argv[pos + 1], &created)
    ||  strlen(argv[pos + 2]) > NAME_MAX
    ||  strlen(argv[pos + 3]) > TEXT_MAX
    ||  strlen(argv[pos + 4]) > TEXT_MAX) {
        fprintf(stderr, "Usage: %s [-p port] creator created name"
            " title description\n", argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    Sub p = sub_new();
    if (p == NULL)
        return cli_close(clnt, "sub_new", ENOMEM);
    sub_set_creator_id(p, creator);
    sub_set_created(p, created);
    sub_set_name(p, argv[pos + 2]);
    sub_set_title(p, argv[pos + 3]);
    sub_set_description(p, argv[pos + 4]);
    status_t rc = sub_add(tcp_client_connection(clnt), p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    dbid_t id = sub_id(p);
    sub_free(p);
    int result = cli_close(clnt, "sub_add", cause);
    if (result != EXIT_SUCCESS)
        return result;
    printf("%" PRId64 "\n", id);
    return cli_output();
}
