#include <assert.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cli_common.h"

// A single raw field on stdout, followed by a newline.
static bool print_field(User u, const char *field)
{
    assert(u != NULL);
    assert(field != NULL);

    if (strcmp(field, "id") == 0)
        printf("%" PRId64 "\n", user_id(u));
    else if (strcmp(field, "recommended_by_user") == 0)
        printf("%" PRId64 "\n", user_recommended_by_user(u));
    else if (strcmp(field, "name") == 0)
        printf("%s\n", user_name(u));
    else if (strcmp(field, "nick") == 0)
        printf("%s\n", user_nick(u));
    else if (strcmp(field, "email") == 0)
        printf("%s\n", user_email(u));
    else if (strcmp(field, "created") == 0)
        printf("%" PRId64 "\n", user_created(u));
    else if (strcmp(field, "modified") == 0)
        printf("%" PRId64 "\n", user_modified(u));
    else if (strcmp(field, "deleted") == 0)
        printf("%" PRId64 "\n", user_deleted(u));
    else if (strcmp(field, "flags") == 0)
        printf("%" PRIu64 "\n", user_flags(u));
    else if (strcmp(field, "cannot_log_in_until") == 0)
        printf("%" PRId64 "\n", user_cannot_log_in_until(u));
    else if (strcmp(field, "cannot_post_until") == 0)
        printf("%" PRId64 "\n", user_cannot_post_until(u));
    else if (strcmp(field, "cannot_moderate_until") == 0)
        printf("%" PRId64 "\n", user_cannot_moderate_until(u));
    else if (strcmp(field, "cannot_metamoderate_until") == 0)
        printf("%" PRId64 "\n", user_cannot_metamoderate_until(u));
    else if (strcmp(field, "cannot_recommend_until") == 0)
        printf("%" PRId64 "\n", user_cannot_recommend_until(u));
    else if (strcmp(field, "ghosted_until") == 0)
        printf("%" PRId64 "\n", user_ghosted_until(u));
    else if (strcmp(field, "posts") == 0)
        printf("%" PRIu64 "\n", user_posts(u));
    else if (strcmp(field, "comments") == 0)
        printf("%" PRIu64 "\n", user_comments(u));
    else if (strcmp(field, "post_upvotes") == 0)
        printf("%" PRIu64 "\n", user_post_upvotes(u));
    else if (strcmp(field, "post_downvotes") == 0)
        printf("%" PRIu64 "\n", user_post_downvotes(u));
    else if (strcmp(field, "comment_upvotes") == 0)
        printf("%" PRIu64 "\n", user_comment_upvotes(u));
    else if (strcmp(field, "comment_downvotes") == 0)
        printf("%" PRIu64 "\n", user_comment_downvotes(u));
    else if (strcmp(field, "moderations_fair") == 0)
        printf("%" PRIu64 "\n", user_moderations_fair(u));
    else if (strcmp(field, "moderations_unfair") == 0)
        printf("%" PRIu64 "\n", user_moderations_unfair(u));
    else if (strcmp(field, "metamoderations_agreed") == 0)
        printf("%" PRIu64 "\n", user_metamoderations_agreed(u));
    else if (strcmp(field, "metamoderations_disagreed") == 0)
        printf("%" PRIu64 "\n", user_metamoderations_disagreed(u));
    else if (strcmp(field, "modpoints_expire") == 0)
        printf("%" PRId64 "\n", user_modpoints_expire(u));
    else if (strcmp(field, "modpoints") == 0)
        printf("%" PRIu32 "\n", user_modpoints(u));
    else
        return false;

    return true;
}

int main(int argc, char **argv)
{
    uint16_t port;
    int pos = cli_options(argc, argv, &port);
    dbid_t id = 0;
    status_t (*lookup)(connection, const char *, User) = NULL;
    if (pos >= 0 && argc - pos == 3) {
        if (strcmp(argv[pos], "name") == 0)
            lookup = user_get_by_name;
        else if (strcmp(argv[pos], "nick") == 0)
            lookup = user_get_by_nick;
        else if (strcmp(argv[pos], "email") == 0)
            lookup = user_get_by_email;
        if (lookup != NULL)
            pos++;
    }
    if (pos < 0 || argc - pos != 2
    || (lookup == NULL && (!cli_int64(argv[pos], &id) || id <= 0))) {
        fprintf(stderr, "Usage: %s [-p port] id field\n"
            "       %s [-p port] name|nick|email key field\n",
            argv[0], argv[0]);
        return CLI_USAGE;
    }
    tcp_client clnt = cli_connect(port);
    User u = user_new();
    if (u == NULL)
        return cli_close(clnt, "user_new", ENOMEM);
    errno = 0;
    connection conn = tcp_client_connection(clnt);
    status_t rc = lookup != NULL ? lookup(conn, argv[pos], u)
        : user_get_by_id(conn, id, u);
    int cause = rc ? 0 : (errno != 0 ? errno : EIO);
    int result = cli_close(clnt, "user_get", cause);
    if (result == EXIT_SUCCESS) {
        if (!print_field(u, argv[pos + 1])) {
            fprintf(stderr, "Unknown field: %s\n", argv[pos + 1]);
            result = CLI_USAGE;
        } else
            result = cli_output();
    }
    user_free(u);
    return result;
}
