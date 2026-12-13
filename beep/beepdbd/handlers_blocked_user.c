#include <assert.h>
#include <errno.h>

#include <db_blocked_user.h>
#include <beep_blocked_user_internal.h>
#include <cbuf.h>
#include <dispatch.h>
#include <handlers_blocked_user.h>

status_t blocked_user_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_BLOCKED_USER_ADD
        || request == BEEP_BLOCKED_USER_GET
        || request == BEEP_BLOCKED_USER_DELETE);

    dbid_t sub_id, user_id;
    struct blocked_user_tag record;
    blocked_user_init(&record);
    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &sub_id)
    ||  !readbuf_int64(conn, &user_id)
    ||  (request == BEEP_BLOCKED_USER_ADD && !blocked_user_recv(&record, conn))
    ||  !readbuf_object_end(conn))
        return failure;

    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    status_t rc;
    switch (request) {
        case BEEP_BLOCKED_USER_ADD:
            rc = bdb_blocked_user_add(db, sub_id, user_id, &record);
            break;
        case BEEP_BLOCKED_USER_GET:
            rc = bdb_blocked_user_get(db, sub_id, user_id, &record);
            break;
        case BEEP_BLOCKED_USER_DELETE:
            rc = bdb_blocked_user_delete(db, sub_id, user_id);
            break;
        default:
            return failure;
    }
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!rc)
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK || request != BEEP_BLOCKED_USER_GET)
        return success;
    if (!blocked_user_write(&record, conn))
        return failure;
    return connection_flush(conn);
}

status_t blocked_user_list_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_BLOCKED_USER_LIST_BY_SUB
        || request == BEEP_BLOCKED_USER_LIST_BY_USER);
    dbid_t id, after;
    uint32_t limit;
    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &id)
    ||  !readbuf_int64(conn, &after)
    ||  !readbuf_uint32(conn, &limit)
    ||  !readbuf_object_end(conn))
        return failure;

    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct blocked_user_entry entries[BEEP_BLOCKED_USER_PAGE_MAX];
    uint32_t count;
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    bool by_sub = request == BEEP_BLOCKED_USER_LIST_BY_SUB;
    if (!bdb_blocked_user_list(db, by_sub, id, after, entries, limit, &count))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;

    if (!writebuf_array_start(conn) || !writebuf_uint32(conn, count))
        return failure;
    for (uint32_t i = 0; i < count; i++) {
        const struct blocked_user_entry *e = &entries[i];
        if (!writebuf_object_start(conn)
        ||  !writebuf_int64(conn, e->sub_id)
        ||  !writebuf_int64(conn, e->user_id)
        ||  !writebuf_int64(conn, e->created)
        ||  !writebuf_int64(conn, e->moderator_id)
        ||  !writebuf_int64(conn, e->expires)
        ||  !writebuf_string(conn, e->reason)
        ||  !writebuf_object_end(conn))
            return failure;
    }
    if (!writebuf_array_end(conn))
        return failure;
    return connection_flush(conn);
}

status_t blocked_user_update_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_BLOCKED_USER_UPDATE_EXPIRES
        || request == BEEP_BLOCKED_USER_UPDATE_REASON);
    dbid_t sub_id, user_id;
    timestamp expires = 0;
    text_t reason = {0};
    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &sub_id)
    ||  !readbuf_int64(conn, &user_id)
    ||  !(request == BEEP_BLOCKED_USER_UPDATE_EXPIRES
          ? readbuf_int64(conn, &expires)
          : readbuf_string(conn, reason, sizeof reason))
    ||  !readbuf_object_end(conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!bdb_blocked_user_change(db, request, sub_id, user_id, expires,
            reason))
        r.status = reply_status(errno);
    return writebuf_reply(conn, &r);
}
