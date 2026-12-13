#include <assert.h>
#include <errno.h>

#include <db_comment.h>
#include <beep_comment_internal.h>
#include <cbuf.h>
#include <dispatch.h>
#include <handlers_comment.h>

status_t comment_add_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_COMMENT_ADD);
    struct comment_tag record;
    comment_init(&record);
    if (!comment_recv(&record, conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!bdb_comment_add(db, &record))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;
    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, comment_id(&record))
    ||  !writebuf_object_end(conn))
        return failure;
    return connection_flush(conn);
}

status_t comment_get_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_COMMENT_GET_BY_ID);
    dbid_t id;
    if (!readbuf_object_start(conn) || !readbuf_int64(conn, &id)
    ||  !readbuf_object_end(conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct comment_tag record;
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!bdb_comment_get_by_id(db, id, &record))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;
    if (!comment_write(&record, conn))
        return failure;
    return connection_flush(conn);
}

status_t comment_change_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert((request >= BEEP_COMMENT_UPDATE_TEXT
        && request <= BEEP_COMMENT_UPDATE_FLAGS) || request == BEEP_COMMENT_DELETE);
    dbid_t id;
    text_t val = {0};
    timestamp modified = 0;
    uint32_t set = 0, clear = 0;
    bool edit = request == BEEP_COMMENT_UPDATE_TEXT;
    if (!readbuf_object_start(conn) || !readbuf_int64(conn, &id)
    ||  (edit && (!readbuf_string(conn, val, sizeof val)
        || !readbuf_int64(conn, &modified)))
    ||  (request == BEEP_COMMENT_UPDATE_FLAGS
        && (!readbuf_uint32(conn, &set) || !readbuf_uint32(conn, &clear)))
    ||  !readbuf_object_end(conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    status_t rc = request == BEEP_COMMENT_DELETE ? bdb_comment_delete(db, id)
        : bdb_comment_change(db, request, id, val, modified, set, clear);
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!rc)
        r.status = reply_status(errno);
    return writebuf_reply(conn, &r);
}

status_t comment_list_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_COMMENT_LIST_BY_POST
        || request == BEEP_COMMENT_LIST_BY_USER
        || request == BEEP_COMMENT_LIST_BY_PARENT);
    dbid_t owner, after;
    uint32_t limit;
    if (!readbuf_object_start(conn) || !readbuf_int64(conn, &owner)
    ||  !readbuf_int64(conn, &after) || !readbuf_uint32(conn, &limit)
    ||  !readbuf_object_end(conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct comment_tag records[BEEP_COMMENT_PAGE_MAX];
    uint32_t count = 0;
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!bdb_comment_list(db, request, owner,
        after, records, limit, &count))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;
    if (!writebuf_array_start(conn) || !writebuf_uint32(conn, count))
        return failure;
    for (uint32_t i = 0; i < count; i++) {
        if (!comment_write(&records[i], conn))
            return failure;
    }
    if (!writebuf_array_end(conn))
        return failure;
    return connection_flush(conn);
}
