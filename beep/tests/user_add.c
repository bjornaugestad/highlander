/* Run against a fresh, disposable beepdbd database on localhost. */
#include <errno.h>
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
static const timestamp test_created = 123456789;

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
    const char *email, dbid_t id, timestamp created, int expected_errno)
{
    User u = user_new();
    CHECK(u != NULL);
    user_set_name(u, name);
    user_set_nick(u, nick);
    user_set_email(u, email);
    user_set_id(u, id);
    user_set_created(u, created);

    connection conn = tcp_client_connection(clnt);
    errno = EDOM;
    status_t rc = user_add(conn, u);
    if (expected_errno == 0) {
        CHECK(rc == success);
        CHECK(errno == EDOM);
        CHECK(user_id(u) > 0);
    } else {
        CHECK(rc == failure);
        CHECK(errno == expected_errno);
        CHECK(user_id(u) == id);
    }
    CHECK(user_created(u) == created);
    CHECK(strcmp(user_name(u), name) == 0);
    CHECK(strcmp(user_nick(u), nick) == 0);
    CHECK(strcmp(user_email(u), email) == 0);
    dbid_t result = rc == success ? user_id(u) : 0;
    user_free(u);
    return result;
}

static dbid_t last_id;

static void check_insert_at(tcp_client clnt, const char *name,
    const char *nick, const char *email, timestamp created)
{
    dbid_t id = add(clnt, name, nick, email, 0, created, 0);
    CHECK(id > last_id);
    last_id = id;
}

static void check_insert(tcp_client clnt, const char *name,
    const char *nick, const char *email)
{
    check_insert_at(clnt, name, nick, email, test_created);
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
    const char *nick, const char *email, dbid_t id,
    timestamp created, int expected_errno, const char *good_name,
    const char *good_nick, const char *good_email)
{
    printf("user_add: %s\n", label);
    tcp_client clnt = connect_db();
    CHECK(add(clnt, name, nick, email, id, created, expected_errno) == 0);
    disconnect_db(clnt);

    clnt = connect_db();
    check_insert(clnt, good_name, good_nick, good_email);
    disconnect_db(clnt);
}

static void test_duplicates(void)
{
    test_reject("duplicate name", "tdd_name1", "tdd_nick3",
        "tdd3@example.invalid", 0, test_created, EEXIST,
        "tdd_name3", "tdd_nick3", "tdd3@example.invalid");
    test_reject("duplicate nick", "tdd_name4", "tdd_nick1",
        "tdd4@example.invalid", 0, test_created, EEXIST,
        "tdd_name4", "tdd_nick4", "tdd4@example.invalid");
    test_reject("duplicate email", "tdd_name5", "tdd_nick5",
        "tdd1@example.invalid", 0, test_created, EEXIST,
        "tdd_name5", "tdd_nick5", "tdd5@example.invalid");
}

static void test_invalid(void)
{
    test_reject("empty name", "", "tdd_nick6", "tdd6@example.invalid",
        0, test_created, EINVAL,
        "tdd_name6", "tdd_nick6", "tdd6@example.invalid");
    test_reject("empty nick", "tdd_name7", "", "tdd7@example.invalid",
        0, test_created, EINVAL,
        "tdd_name7", "tdd_nick7", "tdd7@example.invalid");
    test_reject("empty email", "tdd_name8", "tdd_nick8", "",
        0, test_created, EINVAL,
        "tdd_name8", "tdd_nick8", "tdd8@example.invalid");
    test_reject("preassigned id", "tdd_name9", "tdd_nick9",
        "tdd9@example.invalid", 1, test_created, EINVAL,
        "tdd_name9", "tdd_nick9", "tdd9@example.invalid");
}

static void test_timestamps(void)
{
    puts("user_add: caller-supplied timestamps");
    tcp_client clnt = connect_db();
    check_insert_at(clnt, "tdd_name10", "tdd_nick10",
        "tdd10@example.invalid", 1);
    check_insert_at(clnt, "tdd_name11", "tdd_nick11",
        "tdd11@example.invalid", 0);
    disconnect_db(clnt);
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

static void test_updates(void)
{
    puts("user_update: independent changes and readback");
    tcp_client a = connect_db();
    tcp_client b = connect_db();
    connection ca = tcp_client_connection(a);
    connection cb = tcp_client_connection(b);
    User u = user_new();
    User snapshot = user_new();
    CHECK(u != NULL && snapshot != NULL);
    user_set_name(u, "update_name");
    user_set_nick(u, "update_nick");
    user_set_email(u, "update@example.invalid");
    user_set_created(u, test_created);
    user_set_modified(u, 77);
    user_set_posts(u, 42);
    user_set_comments(u, 43);
    user_set_post_upvotes(u, 44);
    user_set_post_downvotes(u, 45);
    user_set_comment_upvotes(u, 99);
    user_set_comment_downvotes(u, 46);
    user_set_moderations_fair(u, 47);
    user_set_moderations_unfair(u, 48);
    user_set_metamoderations_agreed(u, 49);
    user_set_metamoderations_disagreed(u, 50);
    CHECK(user_add(ca, u) == success);
    dbid_t id = user_id(u);
    CHECK(user_get_by_id(cb, id, snapshot) == success);
    CHECK(user_posts(snapshot) == 42);

    errno = EDOM;
    CHECK(user_update_name(ca, id, "new_name") == success);
    CHECK(errno == EDOM);
    CHECK(user_update_nick(cb, id, "new_nick") == success);
    CHECK(user_update_email(ca, id, "new@example.invalid") == success);
    CHECK(user_update_email(cb, id, "new@example.invalid") == success);
    CHECK(user_update_flags(ca, id, 3, 0) == success);
    CHECK(user_update_flags(cb, id, 4, 1) == success);
    CHECK(user_grant_modpoints(ca, id, 5, 800) == success);
    CHECK(user_update_deleted(cb,
        id, 100) == success);
    CHECK(user_update_cannot_log_in_until(cb,
        id, 101) == success);
    CHECK(user_update_cannot_post_until(cb,
        id, 102) == success);
    CHECK(user_update_cannot_moderate_until(cb,
        id, 103) == success);
    CHECK(user_update_cannot_metamoderate_until(cb,
        id, 104) == success);
    CHECK(user_update_ghosted_until(cb,
        id, 105) == success);

    errno = ERANGE;
    CHECK(user_get_by_id(cb, id, u) == success);
    CHECK(errno == ERANGE);
    CHECK(user_id(u) == id);
    CHECK(strcmp(user_name(u), "new_name") == 0);
    CHECK(strcmp(user_nick(u), "new_nick") == 0);
    CHECK(strcmp(user_email(u), "new@example.invalid") == 0);
    CHECK(user_created(u) == test_created);
    CHECK(user_modified(u) == 77);
    CHECK(user_posts(u) == 42);
    CHECK(user_comments(u) == 43);
    CHECK(user_post_upvotes(u) == 44);
    CHECK(user_post_downvotes(u) == 45);
    CHECK(user_comment_upvotes(u) == 99);
    CHECK(user_comment_downvotes(u) == 46);
    CHECK(user_moderations_fair(u) == 47);
    CHECK(user_moderations_unfair(u) == 48);
    CHECK(user_metamoderations_agreed(u) == 49);
    CHECK(user_metamoderations_disagreed(u) == 50);
    CHECK(user_flags(u) == 6);
    CHECK(user_modpoints(u) == 5);
    CHECK(user_modpoints_expire(u) == 800);
    CHECK(user_deleted(u) == 100);
    CHECK(user_cannot_log_in_until(u) == 101);
    CHECK(user_cannot_post_until(u) == 102);
    CHECK(user_cannot_moderate_until(u) == 103);
    CHECK(user_cannot_metamoderate_until(u) == 104);
    CHECK(user_ghosted_until(u) == 105);

    CHECK(strcmp(user_nick(snapshot), "update_nick") == 0);
    disconnect_db(b);

    // A conflicting new secondary key must not remove the old one.
    CHECK(user_update_name(ca, id, "tdd_name1") == failure);
    CHECK(errno == EEXIST);
    disconnect_db(a);

    a = connect_db();
    ca = tcp_client_connection(a);
    CHECK(user_get_by_id(ca, id, u) == success);
    CHECK(strcmp(user_name(u), "new_name") == 0);
    // The old keys were released by successful updates.
    check_insert(a, "update_name", "update_nick",
        "update@example.invalid");
    CHECK(user_update_nick(ca, id, "tdd_nick1") == failure);
    CHECK(errno == EEXIST);
    disconnect_db(a);

    a = connect_db();
    ca = tcp_client_connection(a);
    CHECK(user_update_email(ca, id, "tdd1@example.invalid") == failure);
    CHECK(errno == EEXIST);
    disconnect_db(a);

    a = connect_db();
    ca = tcp_client_connection(a);
    CHECK(user_get_by_id(ca, id, u) == success);
    CHECK(strcmp(user_nick(u), "new_nick") == 0);
    CHECK(strcmp(user_email(u), "new@example.invalid") == 0);
    CHECK(user_update_flags(ca, id, 1, 1) == failure);
    CHECK(errno == EINVAL);
    disconnect_db(a);

    a = connect_db();
    ca = tcp_client_connection(a);
    CHECK(user_get_by_id(ca, id, u) == success);
    CHECK(user_flags(u) == 6);
    CHECK(user_update_name(ca, id, "") == failure);
    CHECK(errno == EINVAL);
    disconnect_db(a);

    a = connect_db();
    ca = tcp_client_connection(a);
    CHECK(user_get_by_id(ca, INT64_MAX, u) == failure);
    CHECK(errno == ENOENT);
    CHECK(user_id(u) == id);
    CHECK(strcmp(user_name(u), "new_name") == 0);
    disconnect_db(a);

    a = connect_db();
    ca = tcp_client_connection(a);
    CHECK(user_update_flags(ca, INT64_MAX, 1, 0) == failure);
    CHECK(errno == ENOENT);
    disconnect_db(a);

    user_free(snapshot);
    user_free(u);
}

static void test_recommendations(void)
{
    tcp_client clnt = connect_db();
    connection conn = tcp_client_connection(clnt);
    User u = user_new();
    CHECK(u != NULL);
    user_set_name(u, "recommended_name");
    user_set_nick(u, "recommended_nick");
    user_set_email(u, "recommended@example.invalid");
    user_set_created(u, test_created);
    CHECK(user_recommended_by_user(u) == 0);
    CHECK(user_cannot_recommend_until(u) == 0);

    user_set_recommended_by_user(u, INT64_MAX);
    CHECK(user_add(conn, u) == failure);
    CHECK(errno == ENOENT);
    CHECK(user_id(u) == 0);
    CHECK(user_recommended_by_user(u) == INT64_MAX);
    disconnect_db(clnt);

    clnt = connect_db();
    conn = tcp_client_connection(clnt);
    CHECK(last_id > 0);
    user_set_recommended_by_user(u, last_id);
    errno = EDOM;
    CHECK(user_add(conn, u) == success);
    CHECK(errno == EDOM);
    dbid_t id = user_id(u);
    CHECK(id > last_id);
    CHECK(user_update_cannot_recommend_until(conn, id, 1234) == success);
    CHECK(user_update_flags(conn, id, 8, 0) == success);
    CHECK(user_get_by_id(conn, id, u) == success);
    CHECK(user_recommended_by_user(u) == last_id);
    CHECK(user_cannot_recommend_until(u) == 1234);
    CHECK(user_flags(u) == 8);
    CHECK(user_update_cannot_recommend_until(conn, id, 0) == success);
    CHECK(user_get_by_id(conn, id, u) == success);
    CHECK(user_cannot_recommend_until(u) == 0);
    CHECK(user_recommended_by_user(u) == last_id);
    CHECK(user_flags(u) == 8);
    CHECK(user_created(u) == test_created);
    CHECK(strcmp(user_name(u), "recommended_name") == 0);
    user_free(u);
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
    test_timestamps();
    test_max_lengths();
    puts("user_add: 19 insert attempts passed");
    test_updates();
    puts("user_update: checks passed");
    test_recommendations();
    puts("user_recommendation: checks passed");
    return EXIT_SUCCESS;
}
