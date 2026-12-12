/* Run against a fresh, disposable beepdbd database on localhost. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <getopt.h>

#include <meta_convert.h>

#include <tcp_client.h>
#include <beepdb_client.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static uint16_t port = 3000;

static tcp_client connect_db(void)
{
    tcp_client clnt = tcp_client_new(SOCKTYPE_TCP);
    CHECK(clnt != NULL);
    CHECK(tcp_client_connect(clnt, "localhost", port) == success);
    return clnt;
}

static void disconnect_db(tcp_client clnt)
{
    status_t rc = tcp_client_close(clnt);
    tcp_client_free(clnt);
    CHECK(rc == success);
}

static dbid_t add(tcp_client clnt, const char *name, const char *nick,
    const char *email, dbid_t id, timestamp created)
{
    User u = user_new();
    CHECK(u != NULL);
    user_set_name(u, name);
    user_set_nick(u, nick);
    user_set_email(u, email);
    user_set_id(u, id);
    user_set_created(u, created);

    dbid_t result = user_add(tcp_client_connection(clnt), u);
    CHECK(user_id(u) == id);
    CHECK(user_created(u) == created);
    CHECK(strcmp(user_name(u), name) == 0);
    CHECK(strcmp(user_nick(u), nick) == 0);
    CHECK(strcmp(user_email(u), email) == 0);
    user_free(u);
    return result;
}

static dbid_t last_id;

static void check_insert(tcp_client clnt, const char *name,
    const char *nick, const char *email)
{
    dbid_t id = add(clnt, name, nick, email, 0, 0);
    CHECK(id > last_id);
    last_id = id;
}

static void test_success(void)
{
    puts("user_add: two inserts on one connection");
    tcp_client clnt = connect_db();
    check_insert(clnt, "tdd_name1", "tdd_nick1", "tdd1@example.invalid");
    check_insert(clnt, "tdd_name2", "tdd_nick2", "tdd2@example.invalid");
    disconnect_db(clnt);
}

/* A failed exchange requires a new connection. Retry with only the
 * offending field corrected, to check that the other keys were not
 * left behind by a failed insert. */
static void test_reject(const char *label, const char *name,
    const char *nick, const char *email, dbid_t id, timestamp created,
    const char *good_name, const char *good_nick, const char *good_email)
{
    printf("user_add: %s\n", label);
    tcp_client clnt = connect_db();
    CHECK(add(clnt, name, nick, email, id, created) == 0);
    disconnect_db(clnt);

    clnt = connect_db();
    check_insert(clnt, good_name, good_nick, good_email);
    disconnect_db(clnt);
}

static void test_duplicates(void)
{
    test_reject("duplicate name", "tdd_name1", "tdd_nick3",
        "tdd3@example.invalid", 0, 0,
        "tdd_name3", "tdd_nick3", "tdd3@example.invalid");
    test_reject("duplicate nick", "tdd_name4", "tdd_nick1",
        "tdd4@example.invalid", 0, 0,
        "tdd_name4", "tdd_nick4", "tdd4@example.invalid");
    test_reject("duplicate email", "tdd_name5", "tdd_nick5",
        "tdd1@example.invalid", 0, 0,
        "tdd_name5", "tdd_nick5", "tdd5@example.invalid");
}

static void test_invalid(void)
{
    test_reject("empty name", "", "tdd_nick6", "tdd6@example.invalid",
        0, 0, "tdd_name6", "tdd_nick6", "tdd6@example.invalid");
    test_reject("empty nick", "tdd_name7", "", "tdd7@example.invalid",
        0, 0, "tdd_name7", "tdd_nick7", "tdd7@example.invalid");
    test_reject("empty email", "tdd_name8", "tdd_nick8", "",
        0, 0, "tdd_name8", "tdd_nick8", "tdd8@example.invalid");
    test_reject("preassigned id", "tdd_name9", "tdd_nick9",
        "tdd9@example.invalid", 1, 0,
        "tdd_name9", "tdd_nick9", "tdd9@example.invalid");
    test_reject("preassigned timestamp", "tdd_name10", "tdd_nick10",
        "tdd10@example.invalid", 0, 1,
        "tdd_name10", "tdd_nick10", "tdd10@example.invalid");
}

static void test_max_lengths(void)
{
    puts("user_add: maximum field lengths");
    name_t name;
    nick_t nick;
    email_t email;
    memset(name, 'n', sizeof name - 1);
    name[sizeof name - 1] = '\0';
    memset(nick, 'k', sizeof nick - 1);
    nick[sizeof nick - 1] = '\0';
    memset(email, 'e', sizeof email - 1);
    email[sizeof email - 1] = '\0';

    tcp_client clnt = connect_db();
    check_insert(clnt, name, nick, email);
    disconnect_db(clnt);
}

int main(int argc, char *argv[])
{
    int c;
    while ((c = getopt(argc, argv, "p:")) != -1) {
        switch (c) {
            case 'p':
                CHECK(touint16_t(optarg, &port) == success && port != 0);
                break;
            default:
                fprintf(stderr, "USAGE: %s [-p port]\n", argv[0]);
                return EXIT_FAILURE;
        }
    }
    CHECK(optind == argc);

    test_success();
    test_duplicates();
    test_invalid();
    test_max_lengths();
    puts("user_add: 19 insert attempts passed");
    return EXIT_SUCCESS;
}
