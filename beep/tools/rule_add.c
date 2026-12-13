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
    dbid_t sub_id;
    uint64_t position;
    if (pos < 0 || argc - pos != 3
    || !cli_int64(argv[pos], &sub_id) || sub_id <= 0
    || !cli_uint64(argv[pos + 1], &position) || position > UINT32_MAX
    || strlen(argv[pos + 2]) > TEXT_MAX) {
        fprintf(stderr, "Usage: %s [-p port] sub_id position text\n", argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    Rule p = rule_new();
    if (p == NULL)
        return cli_close(clnt, "rule_new", ENOMEM);
    rule_set_sub_id(p, sub_id);
    rule_set_position(p, (uint32_t)position);
    rule_set_text(p, argv[pos + 2]);
    errno = 0;
    status_t rc = rule_add(tcp_client_connection(clnt), p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    dbid_t id = rule_id(p);
    rule_free(p);
    int result = cli_close(clnt, "rule_add", cause);
    if (result != EXIT_SUCCESS)
        return result;
    printf("%" PRId64 "\n", id);
    return cli_output();
}
