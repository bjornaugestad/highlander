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
    if (pos < 0 || argc - pos != 2
    || !cli_int64(argv[pos], &id) || id <= 0) {
        fprintf(stderr, "Usage: %s [-p port] id id|sub_id|position|text\n",
            argv[0]);
        return CLI_USAGE;
    }
    const char *field = argv[pos + 1];
    if (strcmp(field, "id") && strcmp(field, "sub_id")
    &&  strcmp(field, "position") && strcmp(field, "text")) {
        fprintf(stderr, "rule_get: unknown field %s\n", field);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    Rule p = rule_new();
    if (p == NULL)
        return cli_close(clnt, "rule_new", ENOMEM);
    errno = 0;
    status_t rc = rule_get_by_id(tcp_client_connection(clnt), id, p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    int result = cli_close(clnt, "rule_get", cause);
    if (result == EXIT_SUCCESS) {
        if (strcmp(field, "id") == 0)
            printf("%" PRId64 "\n", rule_id(p));
        else if (strcmp(field, "sub_id") == 0)
            printf("%" PRId64 "\n", rule_sub_id(p));
        else if (strcmp(field, "position") == 0)
            printf("%" PRIu32 "\n", rule_position(p));
        else
            printf("%s\n", rule_text(p));
        result = cli_output();
    }
    rule_free(p);
    return result;
}
