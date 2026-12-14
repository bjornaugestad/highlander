#include <assert.h>
#include <errno.h>

#include <db_comment_vote.h>
#include <beep_vote_internal.h>
#include <cbuf.h>
#include <dispatch.h>
#include <handlers_comment_vote.h>

status_t comment_vote_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_COMMENT_VOTE_SET
        || request == BEEP_COMMENT_VOTE_GET
        || request == BEEP_COMMENT_VOTE_DELETE);
    dbid_t comment_id, user_id;
    struct vote_tag record;
    vote_init(&record);
    if (!readbuf_object_start(conn)
    ||  !readbuf_int64(conn, &comment_id)
    ||  !readbuf_int64(conn, &user_id)
    ||  (request == BEEP_COMMENT_VOTE_SET && !vote_recv(&record, conn))
    ||  !readbuf_object_end(conn))
        return failure;
    bdb_server db = connection_arg2(conn);
    assert(db != NULL);
    status_t rc;
    switch (request) {
        case BEEP_COMMENT_VOTE_SET:
            rc = bdb_comment_vote_set(db, comment_id, user_id, &record);
            break;
        case BEEP_COMMENT_VOTE_GET:
            rc = bdb_comment_vote_get(db, comment_id, user_id, &record);
            break;
        case BEEP_COMMENT_VOTE_DELETE:
            rc = bdb_comment_vote_delete(db, comment_id, user_id);
            break;
        default:
            return failure;
    }
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    if (!rc)
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK || request != BEEP_COMMENT_VOTE_GET)
        return success;
    if (!vote_write(&record, conn))
        return failure;
    return connection_flush(conn);
}

status_t comment_vote_list_handler(connection conn, uint16_t request)
{
    assert(conn != NULL);
    assert(request == BEEP_COMMENT_VOTE_LIST_BY_COMMENT
        || request == BEEP_COMMENT_VOTE_LIST_BY_USER);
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
    struct vote_entry entries[BEEP_VOTE_PAGE_MAX];
    uint32_t count;
    struct beep_reply r = { BEEP_VERSION, request, BEEP_STATUS_OK };
    bool by_comment = request == BEEP_COMMENT_VOTE_LIST_BY_COMMENT;
    if (!bdb_comment_vote_list(db, by_comment, id, after, entries, limit, &count))
        r.status = reply_status(errno);
    if (!writebuf_reply(conn, &r))
        return failure;
    if (r.status != BEEP_STATUS_OK)
        return success;
    if (!writebuf_array_start(conn) || !writebuf_uint32(conn, count))
        return failure;
    for (uint32_t i = 0; i < count; i++) {
        const struct vote_entry *e = &entries[i];
        if (!writebuf_object_start(conn)
        ||  !writebuf_int64(conn, e->object_id)
        ||  !writebuf_int64(conn, e->user_id)
        ||  !writebuf_int64(conn, e->created)
        ||  !writebuf_int32(conn, e->upvotes)
        ||  !writebuf_int32(conn, e->downvotes)
        ||  !writebuf_object_end(conn))
            return failure;
    }
    if (!writebuf_array_end(conn))
        return failure;
    return connection_flush(conn);
}
