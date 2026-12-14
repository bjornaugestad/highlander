#include <assert.h>
#include <errno.h>
#include <string.h>

#include <beepdb_client.h>
#include <beep_user_internal.h>
#include <beep_sub_internal.h>
#include <beep_subscriber_internal.h>
#include <beep_moderator_internal.h>
#include <beep_rule_internal.h>
#include <beep_blocked_user_internal.h>
#include <beep_post_internal.h>
#include <beep_comment_internal.h>
#include <beep_vote_internal.h>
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

static bool valid_vote(int32_t up, int32_t down)
{
    return (up == 1 && down == 0) || (up == 0 && down == 1);
}

static status_t post_vote_request(connection conn, uint16_t request,
    dbid_t post_id, dbid_t user_id, Vote p)
{
    assert(conn != NULL);
    assert(request == BEEP_POST_VOTE_SET || request == BEEP_POST_VOTE_GET
        || request == BEEP_POST_VOTE_DELETE);
    assert(request == BEEP_POST_VOTE_DELETE || p != NULL);
    if (post_id <= 0 || user_id <= 0
    ||  (request == BEEP_POST_VOTE_SET
        && !valid_vote(vote_upvotes(p), vote_downvotes(p))))
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, post_id)
    ||  !writebuf_int64(conn, user_id)
    ||  (request == BEEP_POST_VOTE_SET && !vote_write(p, conn))
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;
    if (request == BEEP_POST_VOTE_GET) {
        struct vote_tag record;
        vote_init(&record);
        errno = 0;
        if (!vote_recv(&record, conn))
            return fail(errno != 0 ? errno : EPROTO);
        if (!valid_vote(record.upvotes, record.downvotes))
            return fail(EPROTO);
        *p = record;
    }
    errno = old_errno;
    return success;
}

status_t post_vote_set(connection conn, dbid_t post_id,
    dbid_t user_id, Vote p)
{
    assert(conn != NULL);
    assert(p != NULL);
    return post_vote_request(conn, BEEP_POST_VOTE_SET, post_id, user_id, p);
}

status_t post_vote_get(connection conn, dbid_t post_id,
    dbid_t user_id, Vote p)
{
    assert(conn != NULL);
    assert(p != NULL);
    return post_vote_request(conn, BEEP_POST_VOTE_GET, post_id, user_id, p);
}

status_t post_vote_delete(connection conn, dbid_t post_id, dbid_t user_id)
{
    assert(conn != NULL);
    return post_vote_request(conn, BEEP_POST_VOTE_DELETE, post_id, user_id,
        NULL);
}

static status_t list_post_votes(connection conn, uint16_t request,
    dbid_t id, dbid_t after, struct vote_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(request == BEEP_POST_VOTE_LIST_BY_POST
        || request == BEEP_POST_VOTE_LIST_BY_USER);
    assert(entries != NULL);
    assert(count != NULL);
    if (id <= 0 || after < 0 || limit == 0 || limit > BEEP_VOTE_PAGE_MAX)
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, id)
    ||  !writebuf_int64(conn, after)
    ||  !writebuf_uint32(conn, limit)
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;
    struct vote_entry records[BEEP_VOTE_PAGE_MAX] = {0};
    uint32_t n;
    bool by_post = request == BEEP_POST_VOTE_LIST_BY_POST;
    errno = 0;
    if (!readbuf_array_start(conn) || !readbuf_uint32(conn, &n))
        return fail(errno != 0 ? errno : EPROTO);
    if (n > limit)
        return fail(EPROTO);
    for (uint32_t i = 0; i < n; i++) {
        struct vote_entry *e = &records[i];
        if (!readbuf_object_start(conn)
        ||  !readbuf_int64(conn, &e->object_id)
        ||  !readbuf_int64(conn, &e->user_id)
        ||  !readbuf_int64(conn, &e->created)
        ||  !readbuf_int32(conn, &e->upvotes)
        ||  !readbuf_int32(conn, &e->downvotes)
        ||  !readbuf_object_end(conn))
            return fail(errno != 0 ? errno : EPROTO);
        dbid_t other = by_post ? e->user_id : e->object_id;
        if (other <= 0 || other == after
        ||  !valid_vote(e->upvotes, e->downvotes)
        ||  (by_post ? e->object_id : e->user_id) != id)
            return fail(EPROTO);
        for (uint32_t j = 0; j < i; j++) {
            if (other == (by_post ? records[j].user_id
                                 : records[j].object_id))
                return fail(EPROTO);
        }
    }
    if (!readbuf_array_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    memcpy(entries, records, n * sizeof *entries);
    *count = n;
    errno = old_errno;
    return success;
}

status_t post_vote_list_by_post(connection conn, dbid_t post_id,
    dbid_t after, struct vote_entry *entries, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    return list_post_votes(conn, BEEP_POST_VOTE_LIST_BY_POST, post_id,
        after, entries, limit, count);
}

status_t post_vote_list_by_user(connection conn, dbid_t user_id,
    dbid_t after, struct vote_entry *entries, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    return list_post_votes(conn, BEEP_POST_VOTE_LIST_BY_USER, user_id,
        after, entries, limit, count);
}

static status_t comment_vote_request(connection conn, uint16_t request,
    dbid_t comment_id, dbid_t user_id, Vote p)
{
    assert(conn != NULL);
    assert(request == BEEP_COMMENT_VOTE_SET || request == BEEP_COMMENT_VOTE_GET
        || request == BEEP_COMMENT_VOTE_DELETE);
    assert(request == BEEP_COMMENT_VOTE_DELETE || p != NULL);
    if (comment_id <= 0 || user_id <= 0
    ||  (request == BEEP_COMMENT_VOTE_SET
        && !valid_vote(vote_upvotes(p), vote_downvotes(p))))
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, comment_id)
    ||  !writebuf_int64(conn, user_id)
    ||  (request == BEEP_COMMENT_VOTE_SET && !vote_write(p, conn))
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;
    if (request == BEEP_COMMENT_VOTE_GET) {
        struct vote_tag record;
        vote_init(&record);
        errno = 0;
        if (!vote_recv(&record, conn))
            return fail(errno != 0 ? errno : EPROTO);
        if (!valid_vote(record.upvotes, record.downvotes))
            return fail(EPROTO);
        *p = record;
    }
    errno = old_errno;
    return success;
}

status_t comment_vote_set(connection conn, dbid_t comment_id,
    dbid_t user_id, Vote p)
{
    assert(conn != NULL);
    assert(p != NULL);
    return comment_vote_request(conn, BEEP_COMMENT_VOTE_SET, comment_id, user_id, p);
}

status_t comment_vote_get(connection conn, dbid_t comment_id,
    dbid_t user_id, Vote p)
{
    assert(conn != NULL);
    assert(p != NULL);
    return comment_vote_request(conn, BEEP_COMMENT_VOTE_GET, comment_id, user_id, p);
}

status_t comment_vote_delete(connection conn, dbid_t comment_id, dbid_t user_id)
{
    assert(conn != NULL);
    return comment_vote_request(conn, BEEP_COMMENT_VOTE_DELETE, comment_id, user_id,
        NULL);
}

static status_t list_comment_votes(connection conn, uint16_t request,
    dbid_t id, dbid_t after, struct vote_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(request == BEEP_COMMENT_VOTE_LIST_BY_COMMENT
        || request == BEEP_COMMENT_VOTE_LIST_BY_USER);
    assert(entries != NULL);
    assert(count != NULL);
    if (id <= 0 || after < 0 || limit == 0 || limit > BEEP_VOTE_PAGE_MAX)
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, id)
    ||  !writebuf_int64(conn, after)
    ||  !writebuf_uint32(conn, limit)
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;
    struct vote_entry records[BEEP_VOTE_PAGE_MAX] = {0};
    uint32_t n;
    bool by_comment = request == BEEP_COMMENT_VOTE_LIST_BY_COMMENT;
    errno = 0;
    if (!readbuf_array_start(conn) || !readbuf_uint32(conn, &n))
        return fail(errno != 0 ? errno : EPROTO);
    if (n > limit)
        return fail(EPROTO);
    for (uint32_t i = 0; i < n; i++) {
        struct vote_entry *e = &records[i];
        if (!readbuf_object_start(conn)
        ||  !readbuf_int64(conn, &e->object_id)
        ||  !readbuf_int64(conn, &e->user_id)
        ||  !readbuf_int64(conn, &e->created)
        ||  !readbuf_int32(conn, &e->upvotes)
        ||  !readbuf_int32(conn, &e->downvotes)
        ||  !readbuf_object_end(conn))
            return fail(errno != 0 ? errno : EPROTO);
        dbid_t other = by_comment ? e->user_id : e->object_id;
        if (other <= 0 || other == after
        ||  !valid_vote(e->upvotes, e->downvotes)
        ||  (by_comment ? e->object_id : e->user_id) != id)
            return fail(EPROTO);
        for (uint32_t j = 0; j < i; j++) {
            if (other == (by_comment ? records[j].user_id
                                 : records[j].object_id))
                return fail(EPROTO);
        }
    }
    if (!readbuf_array_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    memcpy(entries, records, n * sizeof *entries);
    *count = n;
    errno = old_errno;
    return success;
}

status_t comment_vote_list_by_comment(connection conn, dbid_t comment_id,
    dbid_t after, struct vote_entry *entries, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    return list_comment_votes(conn, BEEP_COMMENT_VOTE_LIST_BY_COMMENT, comment_id,
        after, entries, limit, count);
}

status_t comment_vote_list_by_user(connection conn, dbid_t user_id,
    dbid_t after, struct vote_entry *entries, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    return list_comment_votes(conn, BEEP_COMMENT_VOTE_LIST_BY_USER, user_id,
        after, entries, limit, count);
}

status_t comment_add(connection conn, Comment p)
{
    assert(conn != NULL);
    assert(p != NULL);

    if (comment_id(p) != 0 || comment_post_id(p) <= 0
    || comment_parent_id(p) < 0 || comment_user_id(p) <= 0
    || comment_upvotes(p) != 0 || comment_downvotes(p) != 0
    || comment_positive_moderations(p) != 0
    || comment_negative_moderations(p) != 0)
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, BEEP_COMMENT_ADD };
    errno = 0;
    if (!writebuf_header(conn, &h) || !comment_write(p, conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, h.request))
        return failure;
    dbid_t id;
    errno = 0;
    if (!readbuf_object_start(conn) || !readbuf_int64(conn, &id)
    ||  !readbuf_object_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    if (id <= 0)
        return fail(EPROTO);
    comment_set_id(p, id);
    errno = old_errno;
    return success;
}

static status_t comment_request(connection conn, uint16_t request, dbid_t id,
    const char *val, timestamp modified, uint32_t set, uint32_t clear)
{
    assert(conn != NULL);
    assert(request == BEEP_COMMENT_GET_BY_ID || request == BEEP_COMMENT_DELETE
        || (request >= BEEP_COMMENT_UPDATE_TEXT
            && request <= BEEP_COMMENT_UPDATE_FLAGS));
    bool edit = request == BEEP_COMMENT_UPDATE_TEXT;
    assert(!edit || val != NULL);
    if (id <= 0 || (edit && strlen(val) > TEXT_MAX) || (set & clear) != 0)
        return fail(EINVAL);
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h) || !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, id)
    ||  (edit && (!writebuf_string(conn, val)
        || !writebuf_int64(conn, modified)))
    ||  (request == BEEP_COMMENT_UPDATE_FLAGS
        && (!writebuf_uint32(conn, set) || !writebuf_uint32(conn, clear)))
    ||  !writebuf_object_end(conn) || !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    return read_status(conn, request);
}

status_t comment_get_by_id(connection conn, dbid_t id, Comment p)
{
    assert(conn != NULL);
    assert(p != NULL);
    int old_errno = errno;
    if (!comment_request(conn, BEEP_COMMENT_GET_BY_ID, id, NULL, 0, 0, 0))
        return failure;
    struct comment_tag record;
    comment_init(&record);
    errno = 0;
    if (!comment_recv(&record, conn))
        return fail(errno != 0 ? errno : EPROTO);
    if (comment_id(&record) != id || comment_post_id(&record) <= 0
    ||  comment_user_id(&record) <= 0 || comment_parent_id(&record) < 0)
        return fail(EPROTO);
    *p = record;
    errno = old_errno;
    return success;
}

status_t comment_update_text(connection conn, dbid_t id, const char *val,
    timestamp modified)
{
    assert(conn != NULL);
    assert(val != NULL);
    int old_errno = errno;
    if (!comment_request(conn, BEEP_COMMENT_UPDATE_TEXT, id, val, modified, 0, 0))
        return failure;
    errno = old_errno;
    return success;
}

status_t comment_update_flags(connection conn, dbid_t id,
    uint32_t set, uint32_t clear)
{
    assert(conn != NULL);
    int old_errno = errno;
    if (!comment_request(conn, BEEP_COMMENT_UPDATE_FLAGS, id, NULL, 0, set, clear))
        return failure;
    errno = old_errno;
    return success;
}

status_t comment_delete(connection conn, dbid_t id)
{
    assert(conn != NULL);
    int old_errno = errno;
    if (!comment_request(conn, BEEP_COMMENT_DELETE, id, NULL, 0, 0, 0))
        return failure;
    errno = old_errno;
    return success;
}

static status_t list_comments(connection conn, uint16_t request, dbid_t owner,
    dbid_t after,
    Comment *comments, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(comments != NULL);
    assert(count != NULL);
    assert(request == BEEP_COMMENT_LIST_BY_POST
        || request == BEEP_COMMENT_LIST_BY_USER
        || request == BEEP_COMMENT_LIST_BY_PARENT);
    if (owner <= 0 || after < 0 || limit == 0
    ||  limit > BEEP_COMMENT_PAGE_MAX)
        return fail(EINVAL);
    for (uint32_t i = 0; i < limit; i++) {
        assert(comments[i] != NULL);
        for (uint32_t j = 0; j < i; j++)
            assert(comments[i] != comments[j]);
    }
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h) || !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, owner) || !writebuf_int64(conn, after)
    ||  !writebuf_uint32(conn, limit) || !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, h.request))
        return failure;
    struct comment_tag records[BEEP_COMMENT_PAGE_MAX];
    uint32_t n;
    errno = 0;
    if (!readbuf_array_start(conn) || !readbuf_uint32(conn, &n))
        return fail(errno != 0 ? errno : EPROTO);
    if (n > limit)
        return fail(EPROTO);
    for (uint32_t i = 0; i < n; i++) {
        comment_init(&records[i]);
        if (!comment_recv(&records[i], conn))
            return fail(errno != 0 ? errno : EPROTO);
        dbid_t id = comment_id(&records[i]);
        if (id <= 0 || id == after || (request == BEEP_COMMENT_LIST_BY_POST
            ? comment_post_id(&records[i])
            : request == BEEP_COMMENT_LIST_BY_USER ? comment_user_id(&records[i])
            : comment_parent_id(&records[i])) != owner
        || comment_parent_id(&records[i]) < 0
        || comment_post_id(&records[i]) <= 0
        || comment_user_id(&records[i]) <= 0)
            return fail(EPROTO);
        for (uint32_t j = 0; j < i; j++) {
            if (comment_id(&records[j]) == id)
                return fail(EPROTO);
        }
    }
    if (!readbuf_array_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    for (uint32_t i = 0; i < n; i++)
        *comments[i] = records[i];
    *count = n;
    errno = old_errno;
    return success;
}

status_t comment_list_by_post(connection conn, dbid_t post_id, dbid_t after,
    Comment *comments, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(comments != NULL);
    assert(count != NULL);
    return list_comments(conn, BEEP_COMMENT_LIST_BY_POST, post_id, after,
        comments, limit, count);
}

status_t comment_list_by_user(connection conn, dbid_t user_id, dbid_t after,
    Comment *comments, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(comments != NULL);
    assert(count != NULL);
    return list_comments(conn, BEEP_COMMENT_LIST_BY_USER, user_id, after,
        comments, limit, count);
}

status_t comment_list_by_parent(connection conn, dbid_t parent_id,
    dbid_t after, Comment *comments, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(comments != NULL);
    assert(count != NULL);
    return list_comments(conn, BEEP_COMMENT_LIST_BY_PARENT, parent_id,
        after, comments, limit, count);
}

status_t post_add(connection conn, Post p)
{
    assert(conn != NULL);
    assert(p != NULL);

    if (post_id(p) != 0 || post_sub_id(p) <= 0 || post_user_id(p) <= 0
    || post_upvotes(p) != 0 || post_downvotes(p) != 0
    || post_positive_moderations(p) != 0
    || post_negative_moderations(p) != 0)
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, BEEP_POST_ADD };
    errno = 0;
    if (!writebuf_header(conn, &h) || !post_write(p, conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, h.request))
        return failure;
    dbid_t id;
    errno = 0;
    if (!readbuf_object_start(conn) || !readbuf_int64(conn, &id)
    ||  !readbuf_object_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    if (id <= 0)
        return fail(EPROTO);
    post_set_id(p, id);
    errno = old_errno;
    return success;
}

static status_t post_request(connection conn, uint16_t request, dbid_t id,
    const char *val, timestamp modified, uint32_t set, uint32_t clear)
{
    assert(conn != NULL);
    assert(request == BEEP_POST_GET_BY_ID || request == BEEP_POST_DELETE
        || (request >= BEEP_POST_UPDATE_TITLE
            && request <= BEEP_POST_UPDATE_FLAGS));
    bool edit = request >= BEEP_POST_UPDATE_TITLE
        && request <= BEEP_POST_UPDATE_TEXT;
    assert(!edit || val != NULL);
    if (id <= 0 || (edit && strlen(val) > TEXT_MAX) || (set & clear) != 0)
        return fail(EINVAL);
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h) || !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, id)
    ||  (edit && (!writebuf_string(conn, val)
        || !writebuf_int64(conn, modified)))
    ||  (request == BEEP_POST_UPDATE_FLAGS
        && (!writebuf_uint32(conn, set) || !writebuf_uint32(conn, clear)))
    ||  !writebuf_object_end(conn) || !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    return read_status(conn, request);
}

status_t post_get_by_id(connection conn, dbid_t id, Post p)
{
    assert(conn != NULL);
    assert(p != NULL);
    int old_errno = errno;
    if (!post_request(conn, BEEP_POST_GET_BY_ID, id, NULL, 0, 0, 0))
        return failure;
    struct post_tag record;
    post_init(&record);
    errno = 0;
    if (!post_recv(&record, conn))
        return fail(errno != 0 ? errno : EPROTO);
    if (post_id(&record) != id || post_sub_id(&record) <= 0
    ||  post_user_id(&record) <= 0)
        return fail(EPROTO);
    *p = record;
    errno = old_errno;
    return success;
}

status_t post_update_title(connection conn, dbid_t id, const char *val,
    timestamp modified)
{
    assert(conn != NULL);
    assert(val != NULL);
    int old_errno = errno;
    if (!post_request(conn, BEEP_POST_UPDATE_TITLE, id, val, modified, 0, 0))
        return failure;
    errno = old_errno;
    return success;
}

status_t post_update_url(connection conn, dbid_t id, const char *val,
    timestamp modified)
{
    assert(conn != NULL);
    assert(val != NULL);
    int old_errno = errno;
    if (!post_request(conn, BEEP_POST_UPDATE_URL, id, val, modified, 0, 0))
        return failure;
    errno = old_errno;
    return success;
}

status_t post_update_text(connection conn, dbid_t id, const char *val,
    timestamp modified)
{
    assert(conn != NULL);
    assert(val != NULL);
    int old_errno = errno;
    if (!post_request(conn, BEEP_POST_UPDATE_TEXT, id, val, modified, 0, 0))
        return failure;
    errno = old_errno;
    return success;
}

status_t post_update_flags(connection conn, dbid_t id,
    uint32_t set, uint32_t clear)
{
    assert(conn != NULL);
    int old_errno = errno;
    if (!post_request(conn, BEEP_POST_UPDATE_FLAGS, id, NULL, 0, set, clear))
        return failure;
    errno = old_errno;
    return success;
}

status_t post_delete(connection conn, dbid_t id)
{
    assert(conn != NULL);
    int old_errno = errno;
    if (!post_request(conn, BEEP_POST_DELETE, id, NULL, 0, 0, 0))
        return failure;
    errno = old_errno;
    return success;
}

static status_t list_posts(connection conn, uint16_t request, dbid_t owner,
    dbid_t after,
    Post *posts, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(posts != NULL);
    assert(count != NULL);
    assert(request == BEEP_POST_LIST_BY_SUB
        || request == BEEP_POST_LIST_BY_USER);
    if (owner <= 0 || after < 0 || limit == 0
    ||  limit > BEEP_POST_PAGE_MAX)
        return fail(EINVAL);
    for (uint32_t i = 0; i < limit; i++) {
        assert(posts[i] != NULL);
        for (uint32_t j = 0; j < i; j++)
            assert(posts[i] != posts[j]);
    }
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h) || !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, owner) || !writebuf_int64(conn, after)
    ||  !writebuf_uint32(conn, limit) || !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, h.request))
        return failure;
    struct post_tag records[BEEP_POST_PAGE_MAX];
    uint32_t n;
    errno = 0;
    if (!readbuf_array_start(conn) || !readbuf_uint32(conn, &n))
        return fail(errno != 0 ? errno : EPROTO);
    if (n > limit)
        return fail(EPROTO);
    for (uint32_t i = 0; i < n; i++) {
        post_init(&records[i]);
        if (!post_recv(&records[i], conn))
            return fail(errno != 0 ? errno : EPROTO);
        dbid_t id = post_id(&records[i]);
        if (id <= 0 || id == after || (request == BEEP_POST_LIST_BY_SUB
            ? post_sub_id(&records[i]) : post_user_id(&records[i])) != owner)
            return fail(EPROTO);
        for (uint32_t j = 0; j < i; j++) {
            if (post_id(&records[j]) == id)
                return fail(EPROTO);
        }
    }
    if (!readbuf_array_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    for (uint32_t i = 0; i < n; i++)
        *posts[i] = records[i];
    *count = n;
    errno = old_errno;
    return success;
}

status_t post_list_by_sub(connection conn, dbid_t sub_id, dbid_t after,
    Post *posts, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(posts != NULL);
    assert(count != NULL);
    return list_posts(conn, BEEP_POST_LIST_BY_SUB, sub_id, after,
        posts, limit, count);
}

status_t post_list_by_user(connection conn, dbid_t user_id, dbid_t after,
    Post *posts, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(posts != NULL);
    assert(count != NULL);
    return list_posts(conn, BEEP_POST_LIST_BY_USER, user_id, after,
        posts, limit, count);
}

static status_t list_subs(connection conn, uint16_t request,
    dbid_t creator, dbid_t after, Sub *subs,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(request == BEEP_SUB_LIST
        || request == BEEP_SUB_LIST_BY_CREATOR);
    assert(subs != NULL);
    assert(count != NULL);

    bool secondary = request == BEEP_SUB_LIST_BY_CREATOR;
    if ((secondary && creator <= 0) || after < 0
    ||  limit == 0 || limit > BEEP_SUB_PAGE_MAX)
        return fail(EINVAL);
    for (uint32_t i = 0; i < limit; i++) {
        assert(subs[i] != NULL);
    }

    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  (secondary && !writebuf_int64(conn, creator))
    ||  !writebuf_int64(conn, after)
    ||  !writebuf_uint32(conn, limit)
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;

    // Stage the entire page so that a failed exchange changes no Sub.
    struct sub_tag records[BEEP_SUB_PAGE_MAX];
    uint32_t n;
    errno = 0;
    if (!readbuf_array_start(conn) || !readbuf_uint32(conn, &n))
        return fail(errno != 0 ? errno : EPROTO);
    if (n > limit)
        return fail(EPROTO);
    for (uint32_t i = 0; i < n; i++) {
        sub_init(&records[i]);
        if (!sub_recv(&records[i], conn))
            return fail(errno != 0 ? errno : EPROTO);
        dbid_t id = sub_id(&records[i]);
        if (id <= 0 || id == after || (secondary
        && sub_creator_id(&records[i]) != creator))
            return fail(EPROTO);
        for (uint32_t j = 0; j < i; j++) {
            if (sub_id(&records[j]) == id)
                return fail(EPROTO);
        }
    }
    if (!readbuf_array_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    for (uint32_t i = 0; i < n; i++)
        *subs[i] = records[i];
    *count = n;
    errno = old_errno;
    return success;
}

status_t sub_list(connection conn, dbid_t after, Sub *subs,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(subs != NULL);
    assert(count != NULL);

    return list_subs(conn, BEEP_SUB_LIST, 0, after, subs, limit, count);
}

status_t sub_list_by_creator(connection conn, dbid_t creator,
    dbid_t after, Sub *subs, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(subs != NULL);
    assert(count != NULL);

    return list_subs(conn, BEEP_SUB_LIST_BY_CREATOR, creator,
        after, subs, limit, count);
}

// Add/get/delete share the same composite-key request prefix.
static status_t subscriber_request(connection conn, uint16_t request,
    dbid_t sub_id, dbid_t user_id, Subscriber p)
{
    assert(conn != NULL);
    assert(request == BEEP_SUBSCRIBER_ADD
        || request == BEEP_SUBSCRIBER_GET
        || request == BEEP_SUBSCRIBER_DELETE);
    assert(request == BEEP_SUBSCRIBER_DELETE || p != NULL);

    if (sub_id <= 0 || user_id <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, sub_id)
    ||  !writebuf_int64(conn, user_id)
    ||  (request == BEEP_SUBSCRIBER_ADD && !subscriber_write(p, conn))
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;

    if (request == BEEP_SUBSCRIBER_GET) {
        struct subscriber_tag record;
        subscriber_init(&record);
        errno = 0;
        if (!subscriber_recv(&record, conn))
            return fail(errno != 0 ? errno : EPROTO);
        *p = record;
    }
    errno = old_errno;
    return success;
}

status_t subscriber_add(connection conn, dbid_t sub_id, dbid_t user_id,
    Subscriber p)
{
    assert(conn != NULL);
    assert(p != NULL);
    return subscriber_request(conn, BEEP_SUBSCRIBER_ADD, sub_id,
        user_id, p);
}

status_t subscriber_get(connection conn, dbid_t sub_id, dbid_t user_id,
    Subscriber p)
{
    assert(conn != NULL);
    assert(p != NULL);
    return subscriber_request(conn, BEEP_SUBSCRIBER_GET, sub_id,
        user_id, p);
}

status_t subscriber_delete(connection conn, dbid_t sub_id, dbid_t user_id)
{
    assert(conn != NULL);
    return subscriber_request(conn, BEEP_SUBSCRIBER_DELETE, sub_id,
        user_id, NULL);
}

static status_t list_subscribers(connection conn, uint16_t request,
    dbid_t id, dbid_t after, struct subscriber_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(request == BEEP_SUBSCRIBER_LIST_BY_SUB
        || request == BEEP_SUBSCRIBER_LIST_BY_USER);
    assert(entries != NULL);
    assert(count != NULL);
    if (id <= 0 || after < 0 || limit == 0
    ||  limit > BEEP_SUBSCRIBER_PAGE_MAX)
        return fail(EINVAL);

    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, id)
    ||  !writebuf_int64(conn, after)
    ||  !writebuf_uint32(conn, limit)
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;

    struct subscriber_entry records[BEEP_SUBSCRIBER_PAGE_MAX];
    uint32_t n;
    bool by_sub = request == BEEP_SUBSCRIBER_LIST_BY_SUB;
    errno = 0;
    if (!readbuf_array_start(conn) || !readbuf_uint32(conn, &n))
        return fail(errno != 0 ? errno : EPROTO);
    if (n > limit)
        return fail(EPROTO);
    for (uint32_t i = 0; i < n; i++) {
        struct subscriber_entry *e = &records[i];
        if (!readbuf_object_start(conn)
        ||  !readbuf_int64(conn, &e->sub_id)
        ||  !readbuf_int64(conn, &e->user_id)
        ||  !readbuf_int64(conn, &e->created)
        ||  !readbuf_object_end(conn))
            return fail(errno != 0 ? errno : EPROTO);
        dbid_t other = by_sub ? e->user_id : e->sub_id;
        if (other <= 0 || other == after
        ||  (by_sub ? e->sub_id : e->user_id) != id)
            return fail(EPROTO);
        for (uint32_t j = 0; j < i; j++) {
            if (other == (by_sub ? records[j].user_id : records[j].sub_id))
                return fail(EPROTO);
        }
    }
    if (!readbuf_array_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    memcpy(entries, records, n * sizeof *entries);
    *count = n;
    errno = old_errno;
    return success;
}

status_t subscriber_list_by_sub(connection conn, dbid_t sub_id,
    dbid_t after, struct subscriber_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    return list_subscribers(conn, BEEP_SUBSCRIBER_LIST_BY_SUB, sub_id,
        after, entries, limit, count);
}

status_t subscriber_list_by_user(connection conn, dbid_t user_id,
    dbid_t after, struct subscriber_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    return list_subscribers(conn, BEEP_SUBSCRIBER_LIST_BY_USER, user_id,
        after, entries, limit, count);
}

// Add/get/delete share the same composite-key request prefix.
static status_t moderator_request(connection conn, uint16_t request,
    dbid_t sub_id, dbid_t user_id, Moderator p)
{
    assert(conn != NULL);
    assert(request == BEEP_MODERATOR_ADD
        || request == BEEP_MODERATOR_GET
        || request == BEEP_MODERATOR_DELETE);
    assert(request == BEEP_MODERATOR_DELETE || p != NULL);

    if (sub_id <= 0 || user_id <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, sub_id)
    ||  !writebuf_int64(conn, user_id)
    ||  (request == BEEP_MODERATOR_ADD && !moderator_write(p, conn))
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;

    if (request == BEEP_MODERATOR_GET) {
        struct moderator_tag record;
        moderator_init(&record);
        errno = 0;
        if (!moderator_recv(&record, conn))
            return fail(errno != 0 ? errno : EPROTO);
        *p = record;
    }
    errno = old_errno;
    return success;
}

status_t moderator_add(connection conn, dbid_t sub_id, dbid_t user_id,
    Moderator p)
{
    assert(conn != NULL);
    assert(p != NULL);
    return moderator_request(conn, BEEP_MODERATOR_ADD, sub_id,
        user_id, p);
}

status_t moderator_get(connection conn, dbid_t sub_id, dbid_t user_id,
    Moderator p)
{
    assert(conn != NULL);
    assert(p != NULL);
    return moderator_request(conn, BEEP_MODERATOR_GET, sub_id,
        user_id, p);
}

status_t moderator_delete(connection conn, dbid_t sub_id, dbid_t user_id)
{
    assert(conn != NULL);
    return moderator_request(conn, BEEP_MODERATOR_DELETE, sub_id,
        user_id, NULL);
}

static status_t list_moderators(connection conn, uint16_t request,
    dbid_t id, dbid_t after, struct moderator_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(request == BEEP_MODERATOR_LIST_BY_SUB
        || request == BEEP_MODERATOR_LIST_BY_USER);
    assert(entries != NULL);
    assert(count != NULL);
    if (id <= 0 || after < 0 || limit == 0
    ||  limit > BEEP_MODERATOR_PAGE_MAX)
        return fail(EINVAL);

    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, id)
    ||  !writebuf_int64(conn, after)
    ||  !writebuf_uint32(conn, limit)
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;

    struct moderator_entry records[BEEP_MODERATOR_PAGE_MAX];
    uint32_t n;
    bool by_sub = request == BEEP_MODERATOR_LIST_BY_SUB;
    errno = 0;
    if (!readbuf_array_start(conn) || !readbuf_uint32(conn, &n))
        return fail(errno != 0 ? errno : EPROTO);
    if (n > limit)
        return fail(EPROTO);
    for (uint32_t i = 0; i < n; i++) {
        struct moderator_entry *e = &records[i];
        if (!readbuf_object_start(conn)
        ||  !readbuf_int64(conn, &e->sub_id)
        ||  !readbuf_int64(conn, &e->user_id)
        ||  !readbuf_int64(conn, &e->created)
        ||  !readbuf_uint32(conn, &e->permissions)
        ||  !readbuf_object_end(conn))
            return fail(errno != 0 ? errno : EPROTO);
        dbid_t other = by_sub ? e->user_id : e->sub_id;
        if (other <= 0 || other == after
        ||  (by_sub ? e->sub_id : e->user_id) != id)
            return fail(EPROTO);
        for (uint32_t j = 0; j < i; j++) {
            if (other == (by_sub ? records[j].user_id : records[j].sub_id))
                return fail(EPROTO);
        }
    }
    if (!readbuf_array_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    memcpy(entries, records, n * sizeof *entries);
    *count = n;
    errno = old_errno;
    return success;
}

status_t moderator_list_by_sub(connection conn, dbid_t sub_id,
    dbid_t after, struct moderator_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    return list_moderators(conn, BEEP_MODERATOR_LIST_BY_SUB, sub_id,
        after, entries, limit, count);
}

status_t moderator_list_by_user(connection conn, dbid_t user_id,
    dbid_t after, struct moderator_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    return list_moderators(conn, BEEP_MODERATOR_LIST_BY_USER, user_id,
        after, entries, limit, count);
}

status_t moderator_update_permissions(connection conn, dbid_t sub_id,
    dbid_t user_id, uint32_t set, uint32_t clear)
{
    assert(conn != NULL);
    if (sub_id <= 0 || user_id <= 0 || (set & clear) != 0)
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION,
        BEEP_MODERATOR_UPDATE_PERMISSIONS };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, sub_id)
    ||  !writebuf_int64(conn, user_id)
    ||  !writebuf_uint32(conn, set)
    ||  !writebuf_uint32(conn, clear)
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, h.request))
        return failure;
    errno = old_errno;
    return success;
}

status_t rule_add(connection conn, Rule p)
{
    assert(conn != NULL);
    assert(p != NULL);

    if (rule_id(p) != 0 || rule_sub_id(p) <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, BEEP_RULE_ADD };
    errno = 0;
    if (!writebuf_header(conn, &h) || !rule_write(p, conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, h.request))
        return failure;
    dbid_t id;
    errno = 0;
    if (!readbuf_object_start(conn) || !readbuf_int64(conn, &id)
    ||  !readbuf_object_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    if (id <= 0)
        return fail(EPROTO);
    rule_set_id(p, id);
    errno = old_errno;
    return success;
}

static status_t rule_request(connection conn, uint16_t request, dbid_t id,
    const char *val, uint32_t position)
{
    assert(conn != NULL);
    assert(request == BEEP_RULE_GET_BY_ID || request == BEEP_RULE_DELETE
        || request == BEEP_RULE_UPDATE_TEXT
        || request == BEEP_RULE_UPDATE_POSITION);
    assert(request != BEEP_RULE_UPDATE_TEXT || val != NULL);
    if (id <= 0 || (request == BEEP_RULE_UPDATE_TEXT
        && strlen(val) > TEXT_MAX))
        return fail(EINVAL);
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h) || !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, id)
    ||  (request == BEEP_RULE_UPDATE_TEXT && !writebuf_string(conn, val))
    ||  (request == BEEP_RULE_UPDATE_POSITION
        && !writebuf_uint32(conn, position))
    ||  !writebuf_object_end(conn) || !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    return read_status(conn, request);
}

status_t rule_get_by_id(connection conn, dbid_t id, Rule p)
{
    assert(conn != NULL);
    assert(p != NULL);
    int old_errno = errno;
    if (!rule_request(conn, BEEP_RULE_GET_BY_ID, id, NULL, 0))
        return failure;
    struct rule_tag record;
    rule_init(&record);
    errno = 0;
    if (!rule_recv(&record, conn))
        return fail(errno != 0 ? errno : EPROTO);
    if (rule_id(&record) != id || rule_sub_id(&record) <= 0)
        return fail(EPROTO);
    *p = record;
    errno = old_errno;
    return success;
}

status_t rule_update_text(connection conn, dbid_t id, const char *val)
{
    assert(conn != NULL);
    assert(val != NULL);
    int old_errno = errno;
    if (!rule_request(conn, BEEP_RULE_UPDATE_TEXT, id, val, 0))
        return failure;
    errno = old_errno;
    return success;
}

status_t rule_update_position(connection conn, dbid_t id, uint32_t val)
{
    assert(conn != NULL);
    int old_errno = errno;
    if (!rule_request(conn, BEEP_RULE_UPDATE_POSITION, id, NULL, val))
        return failure;
    errno = old_errno;
    return success;
}

status_t rule_delete(connection conn, dbid_t id)
{
    assert(conn != NULL);
    int old_errno = errno;
    if (!rule_request(conn, BEEP_RULE_DELETE, id, NULL, 0))
        return failure;
    errno = old_errno;
    return success;
}

status_t rule_list_by_sub(connection conn, dbid_t sub_id, dbid_t after,
    Rule *rules, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(rules != NULL);
    assert(count != NULL);
    if (sub_id <= 0 || after < 0 || limit == 0
    ||  limit > BEEP_RULE_PAGE_MAX)
        return fail(EINVAL);
    for (uint32_t i = 0; i < limit; i++) {
        assert(rules[i] != NULL);
        for (uint32_t j = 0; j < i; j++)
            assert(rules[i] != rules[j]);
    }
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, BEEP_RULE_LIST_BY_SUB };
    errno = 0;
    if (!writebuf_header(conn, &h) || !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, sub_id) || !writebuf_int64(conn, after)
    ||  !writebuf_uint32(conn, limit) || !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, h.request))
        return failure;
    struct rule_tag records[BEEP_RULE_PAGE_MAX];
    uint32_t n;
    errno = 0;
    if (!readbuf_array_start(conn) || !readbuf_uint32(conn, &n))
        return fail(errno != 0 ? errno : EPROTO);
    if (n > limit)
        return fail(EPROTO);
    for (uint32_t i = 0; i < n; i++) {
        rule_init(&records[i]);
        if (!rule_recv(&records[i], conn))
            return fail(errno != 0 ? errno : EPROTO);
        dbid_t id = rule_id(&records[i]);
        if (id <= 0 || id == after || rule_sub_id(&records[i]) != sub_id)
            return fail(EPROTO);
        for (uint32_t j = 0; j < i; j++) {
            if (rule_id(&records[j]) == id)
                return fail(EPROTO);
        }
    }
    if (!readbuf_array_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    for (uint32_t i = 0; i < n; i++)
        *rules[i] = records[i];
    *count = n;
    errno = old_errno;
    return success;
}

// Add/get/delete share the same composite-key request prefix.
static status_t blocked_user_request(connection conn, uint16_t request,
    dbid_t sub_id, dbid_t user_id, BlockedUser p)
{
    assert(conn != NULL);
    assert(request == BEEP_BLOCKED_USER_ADD
        || request == BEEP_BLOCKED_USER_GET
        || request == BEEP_BLOCKED_USER_DELETE);
    assert(request == BEEP_BLOCKED_USER_DELETE || p != NULL);

    if (sub_id <= 0 || user_id <= 0
    ||  (request == BEEP_BLOCKED_USER_ADD
        && blocked_user_moderator_id(p) <= 0))
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, sub_id)
    ||  !writebuf_int64(conn, user_id)
    ||  (request == BEEP_BLOCKED_USER_ADD && !blocked_user_write(p, conn))
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;

    if (request == BEEP_BLOCKED_USER_GET) {
        struct blocked_user_tag record;
        blocked_user_init(&record);
        errno = 0;
        if (!blocked_user_recv(&record, conn))
            return fail(errno != 0 ? errno : EPROTO);
        if (record.moderator_id <= 0)
            return fail(EPROTO);
        *p = record;
    }
    errno = old_errno;
    return success;
}

status_t blocked_user_add(connection conn, dbid_t sub_id, dbid_t user_id,
    BlockedUser p)
{
    assert(conn != NULL);
    assert(p != NULL);
    return blocked_user_request(conn, BEEP_BLOCKED_USER_ADD, sub_id,
        user_id, p);
}

status_t blocked_user_get(connection conn, dbid_t sub_id, dbid_t user_id,
    BlockedUser p)
{
    assert(conn != NULL);
    assert(p != NULL);
    return blocked_user_request(conn, BEEP_BLOCKED_USER_GET, sub_id,
        user_id, p);
}

status_t blocked_user_delete(connection conn, dbid_t sub_id, dbid_t user_id)
{
    assert(conn != NULL);
    return blocked_user_request(conn, BEEP_BLOCKED_USER_DELETE, sub_id,
        user_id, NULL);
}

static status_t list_blocked_users(connection conn, uint16_t request,
    dbid_t id, dbid_t after, struct blocked_user_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(request == BEEP_BLOCKED_USER_LIST_BY_SUB
        || request == BEEP_BLOCKED_USER_LIST_BY_USER);
    assert(entries != NULL);
    assert(count != NULL);
    if (id <= 0 || after < 0 || limit == 0
    ||  limit > BEEP_BLOCKED_USER_PAGE_MAX)
        return fail(EINVAL);

    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, id)
    ||  !writebuf_int64(conn, after)
    ||  !writebuf_uint32(conn, limit)
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;

    struct blocked_user_entry records[BEEP_BLOCKED_USER_PAGE_MAX] = {0};
    uint32_t n;
    bool by_sub = request == BEEP_BLOCKED_USER_LIST_BY_SUB;
    errno = 0;
    if (!readbuf_array_start(conn) || !readbuf_uint32(conn, &n))
        return fail(errno != 0 ? errno : EPROTO);
    if (n > limit)
        return fail(EPROTO);
    for (uint32_t i = 0; i < n; i++) {
        struct blocked_user_entry *e = &records[i];
        if (!readbuf_object_start(conn)
        ||  !readbuf_int64(conn, &e->sub_id)
        ||  !readbuf_int64(conn, &e->user_id)
        ||  !readbuf_int64(conn, &e->created)
        ||  !readbuf_int64(conn, &e->moderator_id)
        ||  !readbuf_int64(conn, &e->expires)
        ||  !readbuf_string(conn, e->reason, sizeof e->reason)
        ||  !readbuf_object_end(conn))
            return fail(errno != 0 ? errno : EPROTO);
        dbid_t other = by_sub ? e->user_id : e->sub_id;
        if (other <= 0 || other == after || e->moderator_id <= 0
        ||  (by_sub ? e->sub_id : e->user_id) != id)
            return fail(EPROTO);
        for (uint32_t j = 0; j < i; j++) {
            if (other == (by_sub ? records[j].user_id : records[j].sub_id))
                return fail(EPROTO);
        }
    }
    if (!readbuf_array_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    memcpy(entries, records, n * sizeof *entries);
    *count = n;
    errno = old_errno;
    return success;
}

status_t blocked_user_list_by_sub(connection conn, dbid_t sub_id,
    dbid_t after, struct blocked_user_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    return list_blocked_users(conn, BEEP_BLOCKED_USER_LIST_BY_SUB, sub_id,
        after, entries, limit, count);
}

status_t blocked_user_list_by_user(connection conn, dbid_t user_id,
    dbid_t after, struct blocked_user_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    return list_blocked_users(conn, BEEP_BLOCKED_USER_LIST_BY_USER, user_id,
        after, entries, limit, count);
}

static status_t blocked_user_change(connection conn, uint16_t request,
    dbid_t sub_id, dbid_t user_id, timestamp expires, const char *reason)
{
    assert(conn != NULL);
    assert(request == BEEP_BLOCKED_USER_UPDATE_EXPIRES
        || request == BEEP_BLOCKED_USER_UPDATE_REASON);
    assert(request != BEEP_BLOCKED_USER_UPDATE_REASON || reason != NULL);
    if (sub_id <= 0 || user_id <= 0
    ||  (request == BEEP_BLOCKED_USER_UPDATE_REASON
        && strlen(reason) > TEXT_MAX))
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, sub_id)
    ||  !writebuf_int64(conn, user_id)
    ||  !(request == BEEP_BLOCKED_USER_UPDATE_EXPIRES
          ? writebuf_int64(conn, expires) : writebuf_string(conn, reason))
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;
    errno = old_errno;
    return success;
}

status_t blocked_user_update_expires(connection conn, dbid_t sub_id,
    dbid_t user_id, timestamp expires)
{
    assert(conn != NULL);
    return blocked_user_change(conn, BEEP_BLOCKED_USER_UPDATE_EXPIRES,
        sub_id, user_id, expires, NULL);
}

status_t blocked_user_update_reason(connection conn, dbid_t sub_id,
    dbid_t user_id, const char *reason)
{
    assert(conn != NULL);
    assert(reason != NULL);
    return blocked_user_change(conn, BEEP_BLOCKED_USER_UPDATE_REASON,
        sub_id, user_id, 0, reason);
}

status_t sub_add(connection conn, Sub p)
{
    assert(conn != NULL);
    assert(p != NULL);

    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, BEEP_SUB_ADD };
    errno = 0;
    if (!writebuf_header(conn, &h) || !sub_write(p, conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, h.request))
        return failure;

    dbid_t id;
    errno = 0;
    if (!readbuf_object_start(conn) || !readbuf_int64(conn, &id)
    ||  !readbuf_object_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    if (id <= 0)
        return fail(EPROTO);
    sub_set_id(p, id);
    errno = old_errno;
    return success;
}

static status_t sub_get(connection conn, uint16_t request, dbid_t id,
    const char *name, Sub p)
{
    assert(conn != NULL);
    assert(request == BEEP_SUB_GET_BY_ID
        || request == BEEP_SUB_GET_BY_NAME);
    assert(request != BEEP_SUB_GET_BY_NAME || name != NULL);
    assert(p != NULL);

    bool by_name = request == BEEP_SUB_GET_BY_NAME;
    if (by_name ? (name[0] == '\0' || strlen(name) > NAME_MAX)
                : id <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h) || !writebuf_object_start(conn)
    ||  !(by_name ? writebuf_string(conn, name)
                  : writebuf_int64(conn, id))
    ||  !writebuf_object_end(conn) || !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;
    struct sub_tag record;
    sub_init(&record);
    errno = 0;
    if (!sub_recv(&record, conn))
        return fail(errno != 0 ? errno : EPROTO);
    if (sub_id(&record) <= 0
    ||  (by_name ? strcmp(sub_name(&record), name) != 0
                 : sub_id(&record) != id))
        return fail(EPROTO);
    *p = record;
    errno = old_errno;
    return success;
}

status_t sub_get_by_id(connection conn, dbid_t id, Sub p)
{
    assert(conn != NULL);
    assert(p != NULL);
    return sub_get(conn, BEEP_SUB_GET_BY_ID, id, NULL, p);
}

status_t sub_get_by_name(connection conn, const char *name, Sub p)
{
    assert(conn != NULL);
    assert(name != NULL);
    assert(p != NULL);
    return sub_get(conn, BEEP_SUB_GET_BY_NAME, 0, name, p);
}

static status_t sub_change(connection conn, uint16_t request, dbid_t id,
    const char *val, uint32_t set, uint32_t clear)
{
    assert(conn != NULL);
    assert(request >= BEEP_SUB_UPDATE_NAME && request <= BEEP_SUB_DELETE);
    assert(request > BEEP_SUB_UPDATE_DESCRIPTION || val != NULL);

    if (id <= 0)
        return fail(EINVAL);
    if (request <= BEEP_SUB_UPDATE_DESCRIPTION) {
        size_t n = strlen(val);
        if (request == BEEP_SUB_UPDATE_NAME ? (n == 0 || n > NAME_MAX)
                                          : n > TEXT_MAX)
            return fail(EINVAL);
    }
    if (request == BEEP_SUB_UPDATE_FLAGS && (set & clear) != 0)
        return fail(EINVAL);

    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h) || !writebuf_object_start(conn)
    ||  !writebuf_int64(conn, id))
        return fail(errno != 0 ? errno : EIO);
    if (request <= BEEP_SUB_UPDATE_DESCRIPTION && !writebuf_string(conn, val))
        return fail(errno != 0 ? errno : EIO);
    if (request == BEEP_SUB_UPDATE_FLAGS
    &&  (!writebuf_uint32(conn, set) || !writebuf_uint32(conn, clear)))
        return fail(errno != 0 ? errno : EIO);
    if (!writebuf_object_end(conn) || !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;
    errno = old_errno;
    return success;
}

status_t sub_update_name(connection conn, dbid_t id, const char *val)
{
    assert(conn != NULL);
    assert(val != NULL);
    return sub_change(conn, BEEP_SUB_UPDATE_NAME, id, val, 0, 0);
}

status_t sub_update_title(connection conn, dbid_t id, const char *val)
{
    assert(conn != NULL);
    assert(val != NULL);
    return sub_change(conn, BEEP_SUB_UPDATE_TITLE, id, val, 0, 0);
}

status_t sub_update_description(connection conn, dbid_t id, const char *val)
{
    assert(conn != NULL);
    assert(val != NULL);
    return sub_change(conn, BEEP_SUB_UPDATE_DESCRIPTION, id, val, 0, 0);
}

status_t sub_update_flags(connection conn, dbid_t id,
    uint32_t set, uint32_t clear)
{
    assert(conn != NULL);
    return sub_change(conn, BEEP_SUB_UPDATE_FLAGS, id, NULL, set, clear);
}

status_t sub_delete(connection conn, dbid_t id)
{
    assert(conn != NULL);
    return sub_change(conn, BEEP_SUB_DELETE, id, NULL, 0, 0);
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

static status_t list_users(connection conn, uint16_t request,
    dbid_t recommender, dbid_t after, User *users,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(request == BEEP_USER_LIST
        || request == BEEP_USER_LIST_RECOMMENDED_BY);
    assert(users != NULL);
    assert(count != NULL);

    bool secondary = request == BEEP_USER_LIST_RECOMMENDED_BY;
    if ((secondary && recommender <= 0) || after < 0
    ||  limit == 0 || limit > BEEP_USER_PAGE_MAX)
        return fail(EINVAL);
    for (uint32_t i = 0; i < limit; i++) {
        assert(users[i] != NULL);
    }

    int old_errno = errno;
    struct beep_header h = { BEEP_VERSION, request };
    errno = 0;
    if (!writebuf_header(conn, &h)
    ||  !writebuf_object_start(conn)
    ||  (secondary && !writebuf_int64(conn, recommender))
    ||  !writebuf_int64(conn, after)
    ||  !writebuf_uint32(conn, limit)
    ||  !writebuf_object_end(conn)
    ||  !connection_flush(conn))
        return fail(errno != 0 ? errno : EIO);
    if (!read_status(conn, request))
        return failure;

    // Stage the entire page so that a failed exchange changes no User.
    struct user_tag records[BEEP_USER_PAGE_MAX];
    uint32_t n;
    errno = 0;
    if (!readbuf_array_start(conn) || !readbuf_uint32(conn, &n))
        return fail(errno != 0 ? errno : EPROTO);
    if (n > limit)
        return fail(EPROTO);
    for (uint32_t i = 0; i < n; i++) {
        user_init(&records[i]);
        if (!user_recv(&records[i], conn))
            return fail(errno != 0 ? errno : EPROTO);
        dbid_t id = user_id(&records[i]);
        if (id <= 0 || id == after || (secondary
        && user_recommended_by_user(&records[i]) != recommender))
            return fail(EPROTO);
        for (uint32_t j = 0; j < i; j++) {
            if (user_id(&records[j]) == id)
                return fail(EPROTO);
        }
    }
    if (!readbuf_array_end(conn))
        return fail(errno != 0 ? errno : EPROTO);
    for (uint32_t i = 0; i < n; i++)
        *users[i] = records[i];
    *count = n;
    errno = old_errno;
    return success;
}

status_t user_list(connection conn, dbid_t after, User *users,
    uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(users != NULL);
    assert(count != NULL);

    return list_users(conn, BEEP_USER_LIST, 0, after, users, limit, count);
}

status_t user_list_recommended_by(connection conn, dbid_t recommender,
    dbid_t after, User *users, uint32_t limit, uint32_t *count)
{
    assert(conn != NULL);
    assert(users != NULL);
    assert(count != NULL);

    return list_users(conn, BEEP_USER_LIST_RECOMMENDED_BY, recommender,
        after, users, limit, count);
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
