#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <getopt.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cli_common.h"

int cli_options(int argc, char **argv, uint16_t *port)
{
    assert(argc > 0);
    assert(argv != NULL);
    assert(port != NULL);

    *port = 3000;
    int c;
    while ((c = getopt(argc, argv, "+p:")) != -1) {
        uint64_t n;
        if (c != 'p' || !cli_uint64(optarg, &n)
        || n == 0 || n > UINT16_MAX)
            return -1;
        *port = (uint16_t)n;
    }
    return optind;
}

bool cli_int64(const char *s, int64_t *val)
{
    assert(s != NULL);
    assert(val != NULL);

    if (*s == '\0' || isspace((unsigned char)*s))
        return false;
    char *end;
    errno = 0;
    intmax_t n = strtoimax(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0'
    || n < INT64_MIN || n > INT64_MAX)
        return false;
    *val = (int64_t)n;
    return true;
}

bool cli_uint64(const char *s, uint64_t *val)
{
    assert(s != NULL);
    assert(val != NULL);

    if (*s == '\0' || *s == '-' || isspace((unsigned char)*s))
        return false;
    char *end;
    errno = 0;
    uintmax_t n = strtoumax(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || n > UINT64_MAX)
        return false;
    *val = (uint64_t)n;
    return true;
}

int cli_error(const char *operation, int cause)
{
    assert(operation != NULL);
    assert(cause != 0);

    fprintf(stderr, "%s: %s\n", operation, strerror(cause));
    switch (cause) {
        case EEXIST: return CLI_EXISTS;
        case ENOENT: return CLI_NOTFOUND;
        case EAGAIN: return CLI_RETRY;
        case EINVAL: return CLI_INVALID;
        case EBUSY: return CLI_BUSY;
        default: return CLI_ERROR;
    }
}

tcp_client cli_connect(uint16_t port)
{
    assert(port != 0);

    tcp_client clnt = tcp_client_new(SOCKTYPE_TCP);
    if (clnt == NULL) {
        cli_error("tcp_client_new", errno != 0 ? errno : ENOMEM);
        exit(CLI_ERROR);
    }
    errno = 0;
    if (!tcp_client_connect(clnt, "localhost", port)) {
        int cause = errno != 0 ? errno : EIO;
        tcp_client_free(clnt);
        cli_error("tcp_client_connect", cause);
        exit(CLI_ERROR);
    }
    return clnt;
}

int cli_close(tcp_client clnt, const char *operation, int cause)
{
    assert(clnt != NULL);
    assert(operation != NULL);

    errno = 0;
    status_t rc = tcp_client_close(clnt);
    int close_error = errno != 0 ? errno : EIO;
    tcp_client_free(clnt);
    if (cause != 0)
        return cli_error(operation, cause);
    if (!rc) {
        cli_error("tcp_client_close", close_error);
        return CLI_ERROR;
    }
    return EXIT_SUCCESS;
}

int cli_output(void)
{
    if (fflush(stdout) == EOF || ferror(stdout)) {
        cli_error("stdout", errno != 0 ? errno : EIO);
        return CLI_ERROR;
    }
    return EXIT_SUCCESS;
}
