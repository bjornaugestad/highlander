#include <assert.h>
#include <errno.h>

#include <db_sub.h>
#include <beep_sub_internal.h>
#include <cbuf.h>
#include <dispatch.h>
#include <handlers_sub.h>

status_t sub_add_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_SUB_ADD);
    struct sub_tag record;
    sub_init(&record);
    if (!sub_recv(&record, conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!bdb_sub_add(db, &record))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;
    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, sub_id(&record))
    ||  !writebuf_object_end(conn))
        return failure;
    return connection_flush(conn);
}

status_t sub_get_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_SUB_GET_BY_ID || request == BEEP_SUB_GET_BY_NAME);
    dbid_t id = 0;
    name_t name;
    bool by_name = request == BEEP_SUB_GET_BY_NAME;
    if (!readbuf_object_start(conn)
    ||  !(by_name ? readbuf_string(conn, name, sizeof name)
                  : readbuf_int64(conn, &id))
    ||  !readbuf_object_end(conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct sub_tag record;
    status_t rc = by_name ? bdb_sub_get_by_name(db, name, &record)
                          : bdb_sub_get_by_id(db, id, &record);
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!rc)
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;
    if (!sub_write(&record, conn))
        return failure;
    return connection_flush(conn);
}

status_t sub_change_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request >= BEEP_SUB_UPDATE_NAME && request <= BEEP_SUB_DELETE);
    dbid_t id;
    text_t val = {0};
    uint32_t set = 0, clear = 0;
    if (!readbuf_object_start(conn) || !readbuf_int64(conn, &id))
        return failure;
    if (request <= BEEP_SUB_UPDATE_DESCRIPTION
    &&  !readbuf_string(conn, val, sizeof val))
        return failure;
    if (request == BEEP_SUB_UPDATE_FLAGS
    &&  (!readbuf_uint32(conn, &set) || !readbuf_uint32(conn, &clear)))
        return failure;
    if (!readbuf_object_end(conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    status_t rc = request == BEEP_SUB_DELETE ? bdb_sub_delete(db, id)
        : bdb_sub_change(db, request, id, val, set, clear);
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!rc)
        r.status = reply_status(errno);
    return writebuf_reply(conn, &r);
}

status_t sub_list_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_SUB_LIST
        || request == BEEP_SUB_LIST_BY_CREATOR);

    bool secondary = request == BEEP_SUB_LIST_BY_CREATOR;
    dbid_t creator = 0, after;
    uint32_t limit;
    if (!readbuf_object_start(conn)
    ||  (secondary && !readbuf_int64(conn, &creator))
    ||  !readbuf_int64(conn, &after)
    ||  !readbuf_uint32(conn, &limit)
    ||  !readbuf_object_end(conn))
        return failure;

    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    struct sub_tag records[BEEP_SUB_PAGE_MAX];
    uint32_t count = 0;
    if (secondary && creator <= 0)
        r.status = BEEP_STATUS_INVALID;
    else if (!bdb_sub_list(db, creator, after, records, limit, &count))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;

    if (!writebuf_array_start(conn) || !writebuf_uint32(conn, count))
        return failure;
    for (uint32_t i = 0; i < count; i++) {
        if (!sub_write(&records[i], conn))
            return failure;
    }
    return writebuf_array_end(conn) && connection_flush(conn)
        ? success : failure;
}
