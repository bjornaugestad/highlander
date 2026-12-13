#include <assert.h>
#include <errno.h>
#include <string.h>

#include <db_comment.h>
#include <beep_comment_internal.h>
#include <beep_user_internal.h>

static int comment_db_errno(int ret)
{
    assert(ret != 0);
    switch (ret) {
        case DB_KEYEXIST: return EEXIST;
        case DB_NOTFOUND: return ENOENT;
        case DB_FOREIGN_CONFLICT: return EBUSY;
        case DB_LOCK_DEADLOCK:
        case DB_LOCK_NOTGRANTED: return EAGAIN;
        default: return EIO;
    }
}

static status_t abort_comment(bdb_server srv, DB_TXN *txn, int cause)
{
    assert(srv != NULL);
    assert(txn != NULL);
    assert(cause != 0);
    if (!bdb_server_rollback(srv, txn))
        cause = EIO;
    return fail(cause);
}

static int load_comment(DB *db, DB_TXN *txn, dbid_t id, Comment p,
    uint32_t flags)
{
    assert(db != NULL);
    assert(txn != NULL);
    assert(id > 0);
    assert(p != NULL);
    assert(flags == 0 || flags == DB_RMW);
    DBT key = {0}, data = {0};
    key.data = &id;
    key.size = sizeof id;
    data.data = p;
    data.ulen = comment_size();
    data.flags = DB_DBT_USERMEM;
    int ret = db->get(db, txn, &key, &data, flags);
    if (ret != 0)
        return comment_db_errno(ret);
    if (data.size != comment_size() || comment_id(p) != id)
        return EIO;
    return 0;
}

// The caller owns the transaction. Update only the derived comment count.
static int change_comment_count(bdb_server srv, DB_TXN *txn,
    dbid_t user_id, bool adding)
{
    assert(srv != NULL);
    assert(txn != NULL);
    assert(user_id > 0);
    DB *db = bdb_server_get_db(srv, DB_USER_USER);
    struct user_tag record;
    DBT key = {0}, data = {0};
    key.data = &user_id;
    key.size = sizeof user_id;
    data.data = &record;
    data.ulen = user_size();
    data.flags = DB_DBT_USERMEM;
    int ret = db->get(db, txn, &key, &data, DB_RMW);
    if (ret != 0)
        return comment_db_errno(ret);
    if (data.size != user_size() || record.id != user_id)
        return EIO;
    if (adding) {
        if (record.comments == UINT64_MAX)
            return EIO;
        record.comments++;
    } else {
        if (record.comments == 0)
            return EIO;
        record.comments--;
    }
    data.size = user_size();
    ret = db->put(db, txn, &key, &data, 0);
    return ret == 0 ? 0 : comment_db_errno(ret);
}

status_t bdb_comment_add(bdb_server srv, Comment p)
{
    assert(srv != NULL);
    assert(p != NULL);
    if (comment_id(p) != 0 || comment_post_id(p) <= 0
    || comment_parent_id(p) < 0 || comment_user_id(p) <= 0
    || comment_upvotes(p) != 0 || comment_downvotes(p) != 0
    || comment_positive_moderations(p) != 0
    || comment_negative_moderations(p) != 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DB *posts = bdb_server_get_db(srv, DB_SUB_POST);
    dbid_t post_id = comment_post_id(p);
    DBT parent = {0};
    parent.data = &post_id;
    parent.size = sizeof post_id;
    int ret = posts->exists(posts, txn, &parent, 0);
    if (ret != 0)
        return abort_comment(srv, txn, comment_db_errno(ret));
    // A reply must reference an existing comment on the same post.
    if (comment_parent_id(p) != 0) {
        DB *comments = bdb_server_get_db(srv, DB_SUB_POST_COMMENT);
        struct comment_tag previous;
        int cause = load_comment(comments, txn, comment_parent_id(p),
            &previous, 0);
        if (cause != 0)
            return abort_comment(srv, txn, cause);
        if (comment_post_id(&previous) != post_id)
            return abort_comment(srv, txn, EINVAL);
    }
    int cause = change_comment_count(srv, txn, comment_user_id(p), true);
    if (cause != 0)
        return abort_comment(srv, txn, cause);
    DB_SEQUENCE *seq = bdb_server_get_sequence(srv, DB_COMMENT_SEQUENCE);
    db_seq_t next;
    ret = seq->get(seq, NULL, 1, &next, 0);
    if (ret != 0)
        return abort_comment(srv, txn, comment_db_errno(ret));
    if (next <= 0)
        return abort_comment(srv, txn, EIO);
    struct comment_tag record = *p;
    comment_set_id(&record, (dbid_t)next);
    dbid_t id = comment_id(&record);
    DB *db = bdb_server_get_db(srv, DB_SUB_POST_COMMENT);
    DBT key = {0}, data = {0};
    key.data = &id;
    key.size = sizeof id;
    data.data = &record;
    data.size = comment_size();
    ret = db->put(db, txn, &key, &data, DB_NOOVERWRITE);
    if (ret != 0)
        return abort_comment(srv, txn, comment_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    comment_set_id(p, id);
    errno = old_errno;
    return success;
}

status_t bdb_comment_get_by_id(bdb_server srv, dbid_t id, Comment p)
{
    assert(srv != NULL);
    assert(p != NULL);
    if (id <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DB *db = bdb_server_get_db(srv, DB_SUB_POST_COMMENT);
    struct comment_tag record;
    int cause = load_comment(db, txn, id, &record, 0);
    if (cause != 0)
        return abort_comment(srv, txn, cause);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    *p = record;
    errno = old_errno;
    return success;
}

status_t bdb_comment_change(bdb_server srv, uint16_t request, dbid_t id,
    const char *val, timestamp modified, uint32_t set, uint32_t clear)
{
    assert(srv != NULL);
    assert(request >= BEEP_COMMENT_UPDATE_TEXT
        && request <= BEEP_COMMENT_UPDATE_FLAGS);
    assert(request == BEEP_COMMENT_UPDATE_FLAGS || val != NULL);
    if (id <= 0 || (request != BEEP_COMMENT_UPDATE_FLAGS
        && strlen(val) > TEXT_MAX) || (set & clear) != 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DB *db = bdb_server_get_db(srv, DB_SUB_POST_COMMENT);
    struct comment_tag record;
    int cause = load_comment(db, txn, id, &record, DB_RMW);
    if (cause != 0)
        return abort_comment(srv, txn, cause);
    switch (request) {
        case BEEP_COMMENT_UPDATE_TEXT:
            memset(record.text, 0, sizeof record.text);
            comment_set_text(&record, val);
            break;
        case BEEP_COMMENT_UPDATE_FLAGS:
            comment_set_flags(&record, (comment_flags(&record) | set) & ~clear);
            break;
        default:
            return abort_comment(srv, txn, EINVAL);
    }
    if (request != BEEP_COMMENT_UPDATE_FLAGS)
        comment_set_modified(&record, modified);
    DBT key = {0}, data = {0};
    key.data = &id;
    key.size = sizeof id;
    data.data = &record;
    data.size = comment_size();
    int ret = db->put(db, txn, &key, &data, 0);
    if (ret != 0)
        return abort_comment(srv, txn, comment_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}

status_t bdb_comment_delete(bdb_server srv, dbid_t id)
{
    assert(srv != NULL);
    if (id <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DB *db = bdb_server_get_db(srv, DB_SUB_POST_COMMENT);
    struct comment_tag record;
    int cause = load_comment(db, txn, id, &record, DB_RMW);
    if (cause != 0)
        return abort_comment(srv, txn, cause);
    if (record.user_id <= 0)
        return abort_comment(srv, txn, EIO);
    cause = change_comment_count(srv, txn, record.user_id, false);
    if (cause != 0)
        return abort_comment(srv, txn, cause);
    DBT key = {0};
    key.data = &id;
    key.size = sizeof id;
    int ret = db->del(db, txn, &key, 0);
    if (ret != 0)
        return abort_comment(srv, txn, comment_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}

// Close the cursor and transaction before returning a page to the wire.
status_t bdb_comment_list(bdb_server srv, uint16_t request, dbid_t owner, dbid_t after,
    Comment records, uint32_t limit, uint32_t *count)
{
    assert(srv != NULL);
    assert(records != NULL);
    assert(count != NULL);
    assert(request == BEEP_COMMENT_LIST_BY_POST
        || request == BEEP_COMMENT_LIST_BY_USER
        || request == BEEP_COMMENT_LIST_BY_PARENT);
    if (owner <= 0 || after < 0 || limit == 0
    ||  limit > BEEP_COMMENT_PAGE_MAX)
        return fail(EINVAL);
    int old_errno = errno;
    DB *db = bdb_server_get_db(srv,
        request == BEEP_COMMENT_LIST_BY_POST ? DB_COMMENT_POST
        : request == BEEP_COMMENT_LIST_BY_USER ? DB_COMMENT_USER
        : DB_COMMENT_PARENT);
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DBC *cursor;
    int ret = db->cursor(db, txn, &cursor, 0);
    if (ret != 0)
        return abort_comment(srv, txn, comment_db_errno(ret));
    dbid_t id = after, index_key = owner;
    DBT primary = {0}, key = {0}, data = {0};
    primary.data = &id;
    primary.size = sizeof id;
    primary.ulen = sizeof id;
    primary.flags = DB_DBT_USERMEM;
    key.data = &index_key;
    key.size = sizeof index_key;
    key.ulen = sizeof index_key;
    key.flags = DB_DBT_USERMEM;
    data.ulen = comment_size();
    data.flags = DB_DBT_USERMEM;
    uint32_t op = after == 0 ? DB_SET : DB_GET_BOTH_RANGE;
    uint32_t n = 0;
    int cause = 0;
    while (n < limit) {
        data.data = &records[n];
        ret = cursor->pget(cursor, &key, &primary, &data, op);
        if (ret == DB_NOTFOUND)
            break;
        if (ret != 0) {
            cause = comment_db_errno(ret);
            break;
        }
        if (key.size != sizeof index_key || index_key != owner
        ||  primary.size != sizeof id || id <= 0
        ||  data.size != comment_size() || records[n].id != id
        ||  (request == BEEP_COMMENT_LIST_BY_POST ? records[n].post_id
            : request == BEEP_COMMENT_LIST_BY_USER ? records[n].user_id
            : records[n].parent_id) != owner) {
            cause = EIO;
            break;
        }
        op = DB_NEXT_DUP;
        if (id != after)
            n++;
    }
    ret = cursor->close(cursor);
    if (ret != 0 && cause == 0)
        cause = comment_db_errno(ret);
    if (cause != 0)
        return abort_comment(srv, txn, cause);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    *count = n;
    errno = old_errno;
    return success;
}
