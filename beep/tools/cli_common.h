#ifndef BEEP_CLI_COMMON_H
#define BEEP_CLI_COMMON_H

#include <tcp_client.h>
#include <beepdb_client.h>

#ifdef __cplusplus
extern "C" {
#endif

// Exit codes are independent of platform errno values.
enum {
    CLI_ERROR = 1,
    CLI_USAGE = 2,
    CLI_EXISTS = 3,
    CLI_NOTFOUND = 4,
    CLI_RETRY = 5,
    CLI_INVALID = 6,
    CLI_BUSY = 7
};

// Returns the first positional argument, or -1 on invalid options.
int cli_options(int argc, char **argv, uint16_t *port);
bool cli_int64(const char *s, int64_t *val);
bool cli_uint64(const char *s, uint64_t *val);
tcp_client cli_connect(uint16_t port);
int cli_error(const char *operation, int cause);
int cli_close(tcp_client clnt, const char *operation, int cause);
int cli_output(void);

#ifdef __cplusplus
}
#endif

#endif
