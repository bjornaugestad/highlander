#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <getopt.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>

#include <meta_process.h>
#include <meta_convert.h>
#include <tcp_server.h>
#include <connection.h>

#include <bdb_server.h>
#include <cbuf.h>
#include <beep_db.h>
#include <beep_user_internal.h>
#include <db_user.h>

// Default type is SSL. We may enable TCP instead.
static int m_servertype = SOCKTYPE_SSL;
static uint16_t m_port = 3000;

static void parse_command_line(int argc, char *argv[])
{
    const char *options = "tp:";

    int c;

    while ((c = getopt(argc, argv, options)) != -1) {
        switch (c) {
            case 't':
                m_servertype = SOCKTYPE_TCP;
                break;

            case 'p':
                if (!touint16_t(optarg, &m_port) || m_port == 0)
                    die("Invalid port: %s\n", optarg);
                break;

            case '?':
            default:
                fprintf(stderr, "USAGE: %s [-t] [-p port]\n", argv[0]);
                exit(1);
        }
    }

    if (optind != argc)
        die("Unexpected argument: %s\n", argv[optind]);
}

static status_t read_header(connection conn, struct beep_header *h)
{
    return readbuf_header(conn, h);
}

static uint16_t reply_status(int cause)
{
    switch (cause) {
        case EINVAL: return BEEP_STATUS_INVALID;
        case EEXIST: return BEEP_STATUS_EXISTS;
        case EAGAIN: return BEEP_STATUS_RETRY;
        default:     return BEEP_STATUS_IO;
    }
}

// Insert the caller's record, assigning only its primary key.
static status_t user_add_handler(connection conn)
{
    struct user_tag record;
    User u = user_init(&record);


    if (!user_recv(u, conn)) {
        return failure;
    }

    // We get the db object via the connection's optional argument arg2.
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);

    struct beep_reply r = { BEEP_VERSION, BEEP_USER_ADD, BEEP_STATUS_OK };
    dbid_t id = 0;
    if (bdb_user_add(db, u))
        id = user_id(u);
    else
        r.status = reply_status(errno);

    if (!writebuf_reply(conn, &r)) {
        fprintf(stderr, "Could not send reply\n");
        return failure;
    }

    // Gotta write the new dbid too.
    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, id)
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn)) {
        fprintf(stderr, "Could not send new id\n");
        return failure;
    }

    return success;
}

// This callback function kinda expects a serial format defined by us. We have our cbuf code
// already and can amend to that code. We need header parsing, requests, 
//
static void *beep_callback(void *arg)
{
    connection conn = arg;
    struct beep_header h;

    while (read_header(conn, &h)) {

        if (h.version != BEEP_VERSION) {
            fprintf(stderr, "Unknown protocol version %d\n", h.version);
            return NULL;
        }

        status_t status = failure;
        switch(h.request) {
            case BEEP_USER_ADD: 
                status = user_add_handler(conn);
                break;

            default:
                fprintf(stderr, "Unknown request %d\n", h.request);
                break;
        }

        if (status != success)
            break;
    }

    return NULL;
}

int main(int argc, char *argv[])
{
    parse_command_line(argc, argv);

    // Workers created before process_start() must also block SIGTERM.
    sigset_t signals;
    if (sigemptyset(&signals) == -1
    ||  sigaddset(&signals, SIGTERM) == -1
    ||  pthread_sigmask(SIG_BLOCK, &signals, NULL) != 0)
        die("Could not block SIGTERM\n");

    bdb_server db = bdb_server_new();
    tcp_server srv = tcp_server_new(SOCKTYPE_TCP); // Chill with TLS
    tcp_server_set_worker_threads(srv, 4);
    tcp_server_set_queue_size(srv, 10);
    tcp_server_set_block_when_full(srv, true);
    tcp_server_set_retries(srv, 0, 0);


    // Set this one early as it's assigned when connection pool is contructed
    tcp_server_set_service_function(srv, beep_callback, db);
    // Separate pid-file names for instances on different ports.
    char process_name[32] = "beep";
    if (m_port != 3000)
        snprintf(process_name, sizeof process_name, "beep-%u",
            (unsigned)m_port);
    process p = process_new(process_name);

    tcp_server_set_port(srv, m_port);
    if (!tcp_server_init(srv))
        die("tcp_server_init");

    if (!tcp_server_start_via_process(p, srv))
        die("tcp_server_start_via_process\n");

    status_t rc = process_add_object_to_start(p, db, 
        bdb_server_do_func,
        bdb_server_undo_func,
        bdb_server_run_func,
        bdb_server_shutdown_func);

    if (rc != success)
        die("process_add_object_to_start");

    if (!process_start(p, 0))
        die("process_start()");

    // The listener and database are open at this point.
    puts("beepdbd: ready");
    fflush(stdout);

    if (!process_wait_for_shutdown(p))
        die("process_wait_for_shutdown");

    bdb_server_free(db);
    tcp_server_free(srv);
    process_free(p);
    return 0;
}
