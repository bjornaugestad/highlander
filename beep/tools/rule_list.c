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
    dbid_t sub_id, after;
    uint64_t limit;
    if (pos < 0 || argc - pos != 3
    || !cli_int64(argv[pos], &sub_id) || sub_id <= 0
    || !cli_int64(argv[pos + 1], &after) || after < 0
    || !cli_uint64(argv[pos + 2], &limit) || limit == 0
    || limit > BEEP_RULE_PAGE_MAX) {
        fprintf(stderr, "Usage: %s [-p port] sub_id after limit\n", argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    Rule rules[BEEP_RULE_PAGE_MAX];
    uint32_t n = (uint32_t)limit, i = 0, count = 0;
    int cause = 0;
    while (i < n) {
        rules[i] = rule_new();
        if (rules[i] == NULL) {
            cause = ENOMEM;
            break;
        }
        i++;
    }
    if (cause == 0) {
        errno = 0;
        if (!rule_list_by_sub(tcp_client_connection(clnt), sub_id,
            after, rules, n, &count))
            cause = errno != 0 ? errno : EIO;
    }
    int result = cli_close(clnt, "rule_list", cause);
    if (result == EXIT_SUCCESS) {
        for (uint32_t j = 0; j < count; j++)
            printf("%" PRId64 "\n", rule_id(rules[j]));
        result = cli_output();
    }
    while (i > 0)
        rule_free(rules[--i]);
    return result;
}
