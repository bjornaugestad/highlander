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
        fprintf(stderr, "Usage: %s [-p port] id field\n",
            argv[0]);
        return CLI_USAGE;
    }
    const char *field = argv[pos + 1];
    if (strcmp(field, "id")
    &&  strcmp(field, "user_id")
    &&  strcmp(field, "post_id")
    &&  strcmp(field, "created")
    &&  strcmp(field, "modified")
    &&  strcmp(field, "flags")
    &&  strcmp(field, "upvotes")
    &&  strcmp(field, "downvotes")
    &&  strcmp(field, "positive_moderations")
    &&  strcmp(field, "negative_moderations")
    &&  strcmp(field, "parent_id")
    &&  strcmp(field, "text")) {
        fprintf(stderr, "comment_get: unknown field %s\n", field);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    Comment p = comment_new();
    if (p == NULL)
        return cli_close(clnt, "comment_new", ENOMEM);
    errno = 0;
    status_t rc = comment_get_by_id(tcp_client_connection(clnt), id, p);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    int result = cli_close(clnt, "comment_get", cause);
    if (result == EXIT_SUCCESS) {
        if (strcmp(field, "id") == 0)
            printf("%" PRId64 "\n", comment_id(p));
        else if (strcmp(field, "user_id") == 0)
            printf("%" PRId64 "\n", comment_user_id(p));
        else if (strcmp(field, "post_id") == 0)
            printf("%" PRId64 "\n", comment_post_id(p));
        else if (strcmp(field, "created") == 0)
            printf("%" PRId64 "\n", comment_created(p));
        else if (strcmp(field, "modified") == 0)
            printf("%" PRId64 "\n", comment_modified(p));
        else if (strcmp(field, "flags") == 0)
            printf("%" PRIu32 "\n", comment_flags(p));
        else if (strcmp(field, "upvotes") == 0)
            printf("%" PRIu64 "\n", comment_upvotes(p));
        else if (strcmp(field, "downvotes") == 0)
            printf("%" PRIu64 "\n", comment_downvotes(p));
        else if (strcmp(field, "positive_moderations") == 0)
            printf("%" PRIu64 "\n", comment_positive_moderations(p));
        else if (strcmp(field, "negative_moderations") == 0)
            printf("%" PRIu64 "\n", comment_negative_moderations(p));
        else if (strcmp(field, "parent_id") == 0)
            printf("%" PRId64 "\n", comment_parent_id(p));
        else if (strcmp(field, "text") == 0)
            printf("%s\n", comment_text(p));
        result = cli_output();
    }
    comment_free(p);
    return result;
}
