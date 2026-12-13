#include <assert.h>
#include <errno.h>

#include <beepdb_client.h>
#include <cbuf.h>

static status_t reply_error(uint16_t status)
{
    switch (status) {
        case BEEP_STATUS_INVALID: return fail(EINVAL);
        case BEEP_STATUS_EXISTS:  return fail(EEXIST);
        case BEEP_STATUS_RETRY:   return fail(EAGAIN);
        case BEEP_STATUS_IO:      return fail(EIO);
        default:                 return fail(EPROTO);
    }
}

status_t user_add(connection conn, User u)
{
    assert(conn != NULL);
    assert(u != NULL);

    int old_errno = errno;
    errno = 0;
    if (!user_send(u, conn))
        return fail(errno != 0 ? errno : EIO);

    struct beep_reply r;
    errno = 0;
    if (!readbuf_reply(conn, &r))
        return fail(errno != 0 ? errno : EIO);

    if (r.version != BEEP_VERSION || r.request != BEEP_USER_ADD)
        return fail(EPROTO);

    dbid_t id;
    errno = 0;
    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &id)
    ||  !readbuf_object_end(conn))
        return fail(errno != 0 ? errno : EPROTO);

    if (r.status != BEEP_STATUS_OK) {
        if (id != 0)
            return fail(EPROTO);
        return reply_error(r.status);
    }

    if (id <= 0)
        return fail(EPROTO);

    user_set_id(u, id);
    errno = old_errno;
    return success;
}
