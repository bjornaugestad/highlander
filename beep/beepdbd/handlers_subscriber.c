#include <assert.h>
#include <errno.h>

#include <db_subscriber.h>
#include <beep_subscriber_internal.h>
#include <cbuf.h>
#include <dispatch.h>
#include <handlers_subscriber.h>

status_t subscriber_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_SUBSCRIBER_ADD
        || request == BEEP_SUBSCRIBER_GET
        || request == BEEP_SUBSCRIBER_DELETE);

    dbid_t sub_id, user_id;
    struct subscriber_tag record;
    subscriber_init(&record);
    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &sub_id)
    ||  !readbuf_int64(conn, &user_id)
    ||  (request == BEEP_SUBSCRIBER_ADD && !subscriber_recv(&record, conn))
    ||  !readbuf_object_end(conn))
        return failure;

    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    status_t rc;
    switch (request) {
        case BEEP_SUBSCRIBER_ADD:
            rc = bdb_subscriber_add(db, sub_id, user_id, &record);
            break;
        case BEEP_SUBSCRIBER_GET:
            rc = bdb_subscriber_get(db, sub_id, user_id, &record);
            break;
        case BEEP_SUBSCRIBER_DELETE:
            rc = bdb_subscriber_delete(db, sub_id, user_id);
            break;
        default:
            return failure;
    }
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!rc)
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK || request != BEEP_SUBSCRIBER_GET)
        return success;
    if (!subscriber_write(&record, conn))
        return failure;
    return connection_flush(conn);
}

status_t subscriber_list_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_SUBSCRIBER_LIST_BY_SUB
        || request == BEEP_SUBSCRIBER_LIST_BY_USER);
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
    struct subscriber_entry entries[BEEP_SUBSCRIBER_PAGE_MAX];
    uint32_t count;
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    bool by_sub = request == BEEP_SUBSCRIBER_LIST_BY_SUB;
    if (!bdb_subscriber_list(db, by_sub, id, after, entries, limit, &count))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;

    if (!writebuf_array_start(conn) || !writebuf_uint32(conn, count))
        return failure;
    for (uint32_t i = 0; i < count; i++) {
        const struct subscriber_entry *e = &entries[i];
        if (!writebuf_object_start(conn)
        ||  !writebuf_int64(conn, e->sub_id)
        ||  !writebuf_int64(conn, e->user_id)
        ||  !writebuf_int64(conn, e->created)
        ||  !writebuf_object_end(conn))
            return failure;
    }
    if (!writebuf_array_end(conn))
        return failure;
    return connection_flush(conn);
}
