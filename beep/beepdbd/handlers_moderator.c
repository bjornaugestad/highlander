#include <assert.h>
#include <errno.h>

#include <db_moderator.h>
#include <beep_moderator_internal.h>
#include <cbuf.h>
#include <dispatch.h>
#include <handlers_moderator.h>

status_t moderator_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_MODERATOR_ADD
        || request == BEEP_MODERATOR_GET
        || request == BEEP_MODERATOR_DELETE);

    dbid_t sub_id, user_id;
    struct moderator_tag record;
    moderator_init(&record);
    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &sub_id)
    ||  !readbuf_int64(conn, &user_id)
    ||  (request == BEEP_MODERATOR_ADD && !moderator_recv(&record, conn))
    ||  !readbuf_object_end(conn))
        return failure;

    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    status_t rc;
    switch (request) {
        case BEEP_MODERATOR_ADD:
            rc = bdb_moderator_add(db, sub_id, user_id, &record);
            break;
        case BEEP_MODERATOR_GET:
            rc = bdb_moderator_get(db, sub_id, user_id, &record);
            break;
        case BEEP_MODERATOR_DELETE:
            rc = bdb_moderator_delete(db, sub_id, user_id);
            break;
        default:
            return failure;
    }
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!rc)
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK || request != BEEP_MODERATOR_GET)
        return success;
    if (!moderator_write(&record, conn))
        return failure;
    return connection_flush(conn);
}

status_t moderator_list_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_MODERATOR_LIST_BY_SUB
        || request == BEEP_MODERATOR_LIST_BY_USER);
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
    struct moderator_entry entries[BEEP_MODERATOR_PAGE_MAX];
    uint32_t count;
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    bool by_sub = request == BEEP_MODERATOR_LIST_BY_SUB;
    if (!bdb_moderator_list(db, by_sub, id, after, entries, limit, &count))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;

    if (!writebuf_array_start(conn) || !writebuf_uint32(conn, count))
        return failure;
    for (uint32_t i = 0; i < count; i++) {
        const struct moderator_entry *e = &entries[i];
        if (!writebuf_object_start(conn)
        ||  !writebuf_int64(conn, e->sub_id)
        ||  !writebuf_int64(conn, e->user_id)
        ||  !writebuf_int64(conn, e->created)
        ||  !writebuf_uint32(conn, e->permissions)
        ||  !writebuf_object_end(conn))
            return failure;
    }
    if (!writebuf_array_end(conn))
        return failure;
    return connection_flush(conn);
}

status_t moderator_update_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_MODERATOR_UPDATE_PERMISSIONS);
    dbid_t sub_id, user_id;
    uint32_t set, clear;
    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &sub_id)
    ||  !readbuf_int64(conn, &user_id)
    ||  !readbuf_uint32(conn, &set)
    ||  !readbuf_uint32(conn, &clear)
    ||  !readbuf_object_end(conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!bdb_moderator_update_permissions(db, sub_id, user_id, set, clear))
        r.status = reply_status(errno);
    return writebuf_reply(conn, &r);
}
