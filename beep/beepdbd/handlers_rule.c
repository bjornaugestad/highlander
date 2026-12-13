#include <assert.h>
#include <errno.h>

#include <db_rule.h>
#include <beep_rule_internal.h>
#include <cbuf.h>
#include <dispatch.h>
#include <handlers_rule.h>

status_t rule_add_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_RULE_ADD);
    struct rule_tag record;
    rule_init(&record);
    if (!rule_recv(&record, conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!bdb_rule_add(db, &record))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;
    if (!writebuf_object_start(conn)
    ||  !writebuf_int64(conn, rule_id(&record))
    ||  !writebuf_object_end(conn))
        return failure;
    return connection_flush(conn);
}

status_t rule_get_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_RULE_GET_BY_ID);
    dbid_t id;
    if (!readbuf_object_start(conn) || !readbuf_int64(conn, &id)
    ||  !readbuf_object_end(conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct rule_tag record;
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!bdb_rule_get_by_id(db, id, &record))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;
    if (!rule_write(&record, conn))
        return failure;
    return connection_flush(conn);
}

status_t rule_change_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_RULE_UPDATE_TEXT
        || request == BEEP_RULE_UPDATE_POSITION || request == BEEP_RULE_DELETE);
    dbid_t id;
    text_t val = {0};
    uint32_t position = 0;
    if (!readbuf_object_start(conn) || !readbuf_int64(conn, &id)
    ||  (request == BEEP_RULE_UPDATE_TEXT
        && !readbuf_string(conn, val, sizeof val))
    ||  (request == BEEP_RULE_UPDATE_POSITION
        && !readbuf_uint32(conn, &position))
    ||  !readbuf_object_end(conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    status_t rc = request == BEEP_RULE_DELETE ? bdb_rule_delete(db, id)
        : bdb_rule_change(db, request, id, val, position);
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!rc)
        r.status = reply_status(errno);
    return writebuf_reply(conn, &r);
}

status_t rule_list_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_RULE_LIST_BY_SUB);
    dbid_t sub_id, after;
    uint32_t limit;
    if (!readbuf_object_start(conn) || !readbuf_int64(conn, &sub_id)
    ||  !readbuf_int64(conn, &after) || !readbuf_uint32(conn, &limit)
    ||  !readbuf_object_end(conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    struct rule_tag records[BEEP_RULE_PAGE_MAX];
    uint32_t count = 0;
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!bdb_rule_list_by_sub(db, sub_id, after, records, limit, &count))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;
    if (!writebuf_array_start(conn) || !writebuf_uint32(conn, count))
        return failure;
    for (uint32_t i = 0; i < count; i++) {
        if (!rule_write(&records[i], conn))
            return failure;
    }
    if (!writebuf_array_end(conn))
        return failure;
    return connection_flush(conn);
}
