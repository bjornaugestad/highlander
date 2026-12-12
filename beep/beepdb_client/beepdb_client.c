#include <assert.h>

#include <beepdb_client.h>
#include <cbuf.h>

dbid_t user_add(connection conn, User u)
{
    assert(conn != NULL);
    assert(u != NULL);

    if (!user_send(u, conn))
        return 0;

    struct beep_reply r;
    if (!readbuf_reply(conn, &r))
        return 0;

    if (r.version != BEEP_VERSION || r.request != BEEP_USER_ADD)
        return 0;

    dbid_t id;
    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &id)
    ||  !readbuf_object_end(conn))
        return 0;

    if (r.status != 0 || id <= 0)
        return 0;

    return id;
}
