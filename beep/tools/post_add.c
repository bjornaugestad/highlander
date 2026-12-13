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
    dbid_t sub_id, user_id;
    timestamp created;
    if (pos < 0 || argc - pos != 6
    || !cli_int64(argv[pos], &sub_id) || sub_id <= 0
    || !cli_int64(argv[pos + 1], &user_id) || user_id <= 0
    || !cli_int64(argv[pos + 2], &created)
    || strlen(argv[pos + 3]) > TEXT_MAX
    || strlen(argv[pos + 4]) > TEXT_MAX
    || strlen(argv[pos + 5]) > TEXT_MAX) {
        fprintf(stderr, "Usage: %s [-p port] sub_id user_id created"
            " title url text\n", argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    Post p = post_new();
    if (p == NULL)
        return cli_close(clnt, "post_new", ENOMEM);
    post_set_sub_id(p, sub_id);
    post_set_user_id(p, user_id);
    post_set_created(p, created);
    post_set_title(p, argv[pos + 3]);
    post_set_url(p, argv[pos + 4]);
    post_set_text(p, argv[pos + 5]);
    errno = 0;
    status_t rc = post_add(tcp_client_connection(clnt), p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    dbid_t id = post_id(p);
    post_free(p);
    int result = cli_close(clnt, "post_add", cause);
    if (result != EXIT_SUCCESS)
        return result;
    printf("%" PRId64 "\n", id);
    return cli_output();
}
