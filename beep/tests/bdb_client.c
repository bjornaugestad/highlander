// Exercise the database client API using a persistent connection.

#include <stdio.h>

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
        dbid_t newid = user_add(conn, u);
        if (newid == 0)
            die("Did not get a valid dbid for the new user");
    }

    user_free(u);
    rc = tcp_client_close(clnt);
    tcp_client_free(clnt);
    return rc == success ? 0 : 1;
}

