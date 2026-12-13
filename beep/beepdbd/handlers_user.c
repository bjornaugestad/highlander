#include <assert.h>
#include <errno.h>
#include <stdio.h>

#include <bdb_server.h>
#include <beep_user_internal.h>
#include <cbuf.h>

#include <dispatch.h>
#include <handlers_user.h>

// Insert the caller's record, assigning only its primary key.
status_t user_add_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_USER_ADD);

    struct user_tag record;
    User u = user_init(&record);

    if (!user_recv(u, conn)) {
        return failure;
    }

    // We get the db object via the connection's optional argument arg2.
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);

    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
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

status_t user_get_by_id_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_USER_GET_BY_ID);

    dbid_t id;
    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &id)
    ||  !readbuf_object_end(conn))
        return failure;

    struct user_tag record;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);

    struct beep_reply r = { BEEP_VERSION, request,
        BEEP_STATUS_OK };
    if (!bdb_user_get_by_id(db, id, &record))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;
    if (!user_write(&record, conn))
        return failure;
    return connection_flush(conn);
}

status_t user_get_by_key_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_USER_GET_BY_NAME
        || request == BEEP_USER_GET_BY_NICK
        || request == BEEP_USER_GET_BY_EMAIL);

    email_t val;
    if (!readbuf_object_start(conn)
    ||  !readbuf_string(conn, val, sizeof val)
    ||  !readbuf_object_end(conn))
        return failure;

    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct user_tag record;
    status_t rc;
    switch (request) {
        case BEEP_USER_GET_BY_NAME:
            rc = bdb_user_get_by_name(db, val, &record);
            break;
        case BEEP_USER_GET_BY_NICK:
            rc = bdb_user_get_by_nick(db, val, &record);
            break;
        case BEEP_USER_GET_BY_EMAIL:
            rc = bdb_user_get_by_email(db, val, &record);
            break;
        default:
            return failure;
    }

    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!rc)
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;
    if (!user_write(&record, conn))
        return failure;
    return connection_flush(conn);
}

status_t user_delete_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_USER_DEL);

    dbid_t id;
    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &id)
    ||  !readbuf_object_end(conn))
        return failure;

    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!bdb_user_delete(db, id))
        r.status = reply_status(errno);
    return writebuf_reply(conn, &r);
}

status_t user_list_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_USER_LIST
        || request == BEEP_USER_LIST_RECOMMENDED_BY);

    bool secondary = request == BEEP_USER_LIST_RECOMMENDED_BY;
    dbid_t recommender = 0, after;
    uint32_t limit;
    if (!readbuf_object_start(conn)
    ||  (secondary && !readbuf_int64(conn, &recommender))
    ||  !readbuf_int64(conn, &after)
    ||  !readbuf_uint32(conn, &limit)
    ||  !readbuf_object_end(conn))
        return failure;

    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    struct user_tag records[BEEP_USER_PAGE_MAX];
    uint32_t count = 0;
    if (secondary && recommender <= 0)
        r.status = BEEP_STATUS_INVALID;
    else if (!bdb_user_list(db, recommender, after, records, limit, &count))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;

    if (!writebuf_array_start(conn) || !writebuf_uint32(conn, count))
        return failure;
    for (uint32_t i = 0; i < count; i++) {
        if (!user_write(&records[i], conn))
            return failure;
    }
    return writebuf_array_end(conn) && connection_flush(conn)
        ? success : failure;
}

status_t user_change_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request >= BEEP_USER_UPDATE_NAME
        && request <= BEEP_USER_UPDATE_CANNOT_RECOMMEND_UNTIL);

    struct user_change c = { .request = request };
    if (!user_change_read(conn, &c))
        return failure;

    bdb_server db = connection_arg2(conn);
    assert(db != NULL);

    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!bdb_user_change(db, &c))
        r.status = reply_status(errno);
    return writebuf_reply(conn, &r);
}
