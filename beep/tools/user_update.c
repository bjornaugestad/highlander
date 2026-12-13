#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cli_common.h"

typedef status_t (*string_update)(connection, dbid_t, const char *);
typedef status_t (*timestamp_update)(connection, dbid_t, timestamp);

static const struct {
    const char *name;
    string_update fn;
} strings[] = {
    { "name", user_update_name },
    { "nick", user_update_nick },
    { "email", user_update_email },
};

static const struct {
    const char *name;
    timestamp_update fn;
} timestamps[] = {
    { "deleted", user_update_deleted },
    { "cannot_log_in_until", user_update_cannot_log_in_until },
    { "cannot_post_until", user_update_cannot_post_until },
    { "cannot_moderate_until", user_update_cannot_moderate_until },
    { "cannot_metamoderate_until", user_update_cannot_metamoderate_until },
    { "cannot_recommend_until", user_update_cannot_recommend_until },
    { "ghosted_until", user_update_ghosted_until },
};

static int usage(const char *prog)
{
    assert(prog != NULL);

    fprintf(stderr, "Usage: %s [-p port] id field value\n"
        "       %s [-p port] id flags set clear\n"
        "       %s [-p port] id modpoints points expires\n",
        prog, prog, prog);
    return CLI_USAGE;
}

int main(int argc, char **argv)
{
    uint16_t port;
    int pos = cli_options(argc, argv, &port);
    dbid_t id;
    if (pos < 0 || argc - pos < 3 || argc - pos > 4
    || !cli_int64(argv[pos], &id) || id <= 0)
        return usage(argv[0]);

    const char *field = argv[pos + 1];
    const char *value = argv[pos + 2];
    string_update sf = NULL;
    timestamp_update tf = NULL;
    timestamp when = 0;
    uint64_t n = 0, clear = 0;
    bool flags = strcmp(field, "flags") == 0;
    bool modpoints = strcmp(field, "modpoints") == 0;

    for (size_t i = 0; i < sizeof strings / sizeof *strings; i++)
        if (strcmp(field, strings[i].name) == 0)
            sf = strings[i].fn;
    for (size_t i = 0; i < sizeof timestamps / sizeof *timestamps; i++)
        if (strcmp(field, timestamps[i].name) == 0)
            tf = timestamps[i].fn;

    if (sf != NULL || tf != NULL) {
        if (argc - pos != 3 || (tf != NULL && !cli_int64(value, &when)))
            return usage(argv[0]);
    } else if (flags) {
        if (argc - pos != 4 || !cli_uint64(value, &n)
        || !cli_uint64(argv[pos + 3], &clear))
            return usage(argv[0]);
    } else if (modpoints) {
        if (argc - pos != 4 || !cli_uint64(value, &n) || n > UINT32_MAX
        || !cli_int64(argv[pos + 3], &when))
            return usage(argv[0]);
    } else
        return usage(argv[0]);

    tcp_client clnt = cli_connect(port);
    connection conn = tcp_client_connection(clnt);
    errno = 0;
    status_t rc;
    if (sf != NULL)
        rc = sf(conn, id, value);
    else if (tf != NULL)
        rc = tf(conn, id, when);
    else if (flags)
        rc = user_update_flags(conn, id, n, clear);
    else {
        assert(modpoints);
        rc = user_grant_modpoints(conn, id, (uint32_t)n, when);
    }
    return cli_close(clnt, "user_update", rc ? 0 : (errno != 0 ? errno : EIO));
}
