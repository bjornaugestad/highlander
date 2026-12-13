#include <assert.h>
#include <errno.h>
#include <string.h>

#include <beepdb_client.h>
#include <beep_user_internal.h>
#include <cbuf.h>

static status_t reply_error(uint16_t status)
{
    assert(status != BEEP_STATUS_OK);

    switch (status) {
        case BEEP_STATUS_INVALID: return fail(EINVAL);
        case BEEP_STATUS_EXISTS:  return fail(EEXIST);
        case BEEP_STATUS_RETRY:   return fail(EAGAIN);
        case BEEP_STATUS_IO:      return fail(EIO);
        case BEEP_STATUS_NOTFOUND: return fail(ENOENT);
        case BEEP_STATUS_BUSY:   return fail(EBUSY);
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

static status_t read_status(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request != 0);

    struct beep_reply r;
    errno = 0;
    if (!readbuf_reply(conn, &r))
        return fail(errno != 0 ? errno : EIO);
    if (r.version != BEEP_VERSION || r.request != request)
        return fail(EPROTO);
    if (r.status != BEEP_STATUS_OK)
        return reply_error(r.status);
    return success;
}

status_t user_get_by_id(connection conn, dbid_t id, User u)
{
    assert(conn != NULL);
    assert(u != NULL);

    if (id <= 0)
        return fail(EINVAL);

    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, BEEP_USER_GET_BY_ID };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, id)
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);

    if (!read_status(conn, h.request))
        return failure;

    struct user_tag record;
    user_init(&record);
    errno = 0;
    if (!user_recv(&record, conn))
        return fail(errno != 0 ? errno : EPROTO);
    if (record.id != id)
        return fail(EPROTO);

    *u = record;
    errno = old_errno;
    return success;
}

static status_t get_by_key(connection conn, uint16_t request,
    const char *val, size_t maxlen, User u)
{
    assert(conn != NULL);
    assert(request == BEEP_USER_GET_BY_NAME
        || request == BEEP_USER_GET_BY_NICK
        || request == BEEP_USER_GET_BY_EMAIL);
    assert(val != NULL);
    assert(maxlen > 0 && maxlen <= EMAIL_MAX);
    assert(u != NULL);

    size_t n = strlen(val);
    if (n == 0 || n > maxlen)
        return fail(EINVAL);

    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_string(conn, val)
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;

    struct user_tag record;
    user_init(&record);
    errno = 0;
    if (!user_recv(&record, conn))
        return fail(errno != 0 ? errno : EPROTO);
    if (user_id(&record) <= 0)
        return fail(EPROTO);

    const char *actual;
    switch (request) {
        case BEEP_USER_GET_BY_NAME: actual = user_name(&record); break;
        case BEEP_USER_GET_BY_NICK: actual = user_nick(&record); break;
        case BEEP_USER_GET_BY_EMAIL: actual = user_email(&record); break;
        default: return fail(EPROTO);
    }
    if (strcmp(actual, val) != 0)
        return fail(EPROTO);

    *u = record;
    errno = old_errno;
    return success;
}

status_t user_get_by_name(connection conn, const char *val, User u)
{
    assert(conn != NULL);
    assert(val != NULL);
    assert(u != NULL);

    return get_by_key(conn, BEEP_USER_GET_BY_NAME, val, NAME_MAX, u);
}

status_t user_get_by_nick(connection conn, const char *val, User u)
{
    assert(conn != NULL);
    assert(val != NULL);
    assert(u != NULL);

    return get_by_key(conn, BEEP_USER_GET_BY_NICK, val, NICK_MAX, u);
}

status_t user_get_by_email(connection conn, const char *val, User u)
{
    assert(conn != NULL);
    assert(val != NULL);
    assert(u != NULL);

    return get_by_key(conn, BEEP_USER_GET_BY_EMAIL, val, EMAIL_MAX, u);
}

status_t user_delete(connection conn, dbid_t id)
{
    assert(conn != NULL);

    if (id <= 0)
        return fail(EINVAL);

    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, BEEP_USER_DEL };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, id)
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, h.request))
        return failure;

    errno = old_errno;
    return success;
}

static status_t send_change(connection conn, const struct user_change *c)
{
    assert(conn != NULL);
    assert(c != NULL);

    if (c->id <= 0)
        return fail(EINVAL);

    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, c->request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !user_change_write(conn, c)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);

    if (!read_status(conn, h.request))
        return failure;

    errno = old_errno;
    return success;
}

static status_t change_string(connection conn, uint16_t request,
    dbid_t id, const char *val, size_t maxlen)
{
    assert(conn != NULL);
    assert(request == BEEP_USER_UPDATE_NAME
        || request == BEEP_USER_UPDATE_NICK
        || request == BEEP_USER_UPDATE_EMAIL);
    assert(maxlen > 0 && maxlen <= EMAIL_MAX);
    assert(val != NULL);

    size_t n = strlen(val);
    if (n == 0 || n > maxlen)
        return fail(EINVAL);

    struct user_change c = { .request = request, .id = id };
    memcpy(c.text, val, n + 1);
    return send_change(conn, &c);
}

status_t user_update_name(connection conn, dbid_t id,
    const char *val)
{
    assert(conn != NULL);
    assert(val != NULL);

    return change_string(conn, BEEP_USER_UPDATE_NAME, id,
        val, NAME_MAX);
}

status_t user_update_nick(connection conn, dbid_t id,
    const char *val)
{
    assert(conn != NULL);
    assert(val != NULL);

    return change_string(conn, BEEP_USER_UPDATE_NICK, id,
        val, NICK_MAX);
}

status_t user_update_email(connection conn, dbid_t id,
    const char *val)
{
    assert(conn != NULL);
    assert(val != NULL);

    return change_string(conn, BEEP_USER_UPDATE_EMAIL, id,
        val, EMAIL_MAX);
}

static status_t change_timestamp(connection conn, uint16_t request,
    dbid_t id, timestamp val)
{
    assert(conn != NULL);
    assert(request == BEEP_USER_UPDATE_DELETED
        || request == BEEP_USER_UPDATE_CANNOT_LOG_IN_UNTIL
        || request == BEEP_USER_UPDATE_CANNOT_POST_UNTIL
        || request == BEEP_USER_UPDATE_CANNOT_MODERATE_UNTIL
        || request == BEEP_USER_UPDATE_CANNOT_METAMODERATE_UNTIL
        || request == BEEP_USER_UPDATE_CANNOT_RECOMMEND_UNTIL
        || request == BEEP_USER_UPDATE_GHOSTED_UNTIL);

    struct user_change c = { .request = request, .id = id, .when = val };
    return send_change(conn, &c);
}

status_t user_update_deleted(connection conn,
    dbid_t id, timestamp val)
{
    assert(conn != NULL);

    return change_timestamp(conn, BEEP_USER_UPDATE_DELETED,
        id, val);
}

status_t user_update_cannot_log_in_until(connection conn,
    dbid_t id, timestamp val)
{
    assert(conn != NULL);

    return change_timestamp(conn, BEEP_USER_UPDATE_CANNOT_LOG_IN_UNTIL,
        id, val);
}

status_t user_update_cannot_post_until(connection conn,
    dbid_t id, timestamp val)
{
    assert(conn != NULL);

    return change_timestamp(conn, BEEP_USER_UPDATE_CANNOT_POST_UNTIL,
        id, val);
}

status_t user_update_cannot_moderate_until(connection conn,
    dbid_t id, timestamp val)
{
    assert(conn != NULL);

    return change_timestamp(conn, BEEP_USER_UPDATE_CANNOT_MODERATE_UNTIL,
        id, val);
}

status_t user_update_cannot_metamoderate_until(connection conn,
    dbid_t id, timestamp val)
{
    assert(conn != NULL);

    return change_timestamp(conn, BEEP_USER_UPDATE_CANNOT_METAMODERATE_UNTIL,
        id, val);
}

status_t user_update_cannot_recommend_until(connection conn,
    dbid_t id, timestamp val)
{
    assert(conn != NULL);

    return change_timestamp(conn, BEEP_USER_UPDATE_CANNOT_RECOMMEND_UNTIL,
        id, val);
}

status_t user_update_ghosted_until(connection conn,
    dbid_t id, timestamp val)
{
    assert(conn != NULL);

    return change_timestamp(conn, BEEP_USER_UPDATE_GHOSTED_UNTIL,
        id, val);
}

status_t user_update_flags(connection conn, dbid_t id,
    uint64_t set, uint64_t clear)
{
    assert(conn != NULL);

    if ((set & clear) != 0)
        return fail(EINVAL);
    struct user_change c = {
        .request = BEEP_USER_UPDATE_FLAGS, .id = id,
        .set_flags = set, .clear_flags = clear
    };
    return send_change(conn, &c);
}

status_t user_grant_modpoints(connection conn, dbid_t id,
    uint32_t points, timestamp expires)
{
    assert(conn != NULL);

    struct user_change c = {
        .request = BEEP_USER_UPDATE_MODPOINTS, .id = id,
        .points = points, .when = expires
    };
    return send_change(conn, &c);
}
