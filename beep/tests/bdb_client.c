// Exercise the database client API using a persistent connection.

#include <stdio.h>
#include <time.h>

#include <tcp_client.h>
#include <beepdb_client.h>

int main(void)
{
    size_t i, n = 10000;
    tcp_client clnt = tcp_client_new(SOCKTYPE_TCP);
    if (clnt == NULL)
        die("enomem");

    status_t rc = tcp_client_connect(clnt, "::1", 3000);
    if (rc != success)
        die("Failed to connect to server");

    connection conn = tcp_client_connection(clnt);
    User u = user_new();
    if (conn == NULL || u == NULL)
        die("Enomem");

    for (i = 0; i < n; i++) {
        char buf[100];
        sprintf(buf, "%zu", i);
        user_set_name(u, buf);
        user_set_nick(u, buf);
        user_set_email(u, buf);
        user_set_id(u, 0);
        user_set_created(u, (timestamp)time(NULL));
        if (!user_add(conn, u))
            die_perror("user_add");
    }

    user_free(u);
    rc = tcp_client_close(clnt);
    tcp_client_free(clnt);
    return rc == success ? 0 : 1;
}

