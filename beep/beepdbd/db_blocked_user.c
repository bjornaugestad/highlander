#include <assert.h>
#include <errno.h>
#include <string.h>

#include <db_blocked_user.h>
#include <beep_blocked_user_internal.h>
#include <beep_relation_key.h>

static int blocked_user_db_errno(int ret)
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

static status_t abort_blocked_user(bdb_server srv, DB_TXN *txn, int cause)
{
    assert(srv != NULL);
    assert(txn != NULL);
    assert(cause != 0);
    if (!bdb_server_rollback(srv, txn))
        cause = EIO;
    return fail(cause);
}

static int check_parent(bdb_server srv, DB_TXN *txn, int index, dbid_t id)
{
    assert(srv != NULL);
    assert(txn != NULL);
    assert(index == DB_SUB_SUB || index == DB_USER_USER);
    assert(id > 0);
    DB *db = bdb_server_get_db(srv, index);
    DBT key = {0};
    key.data = &id;
    key.size = sizeof id;
    int ret = db->exists(db, txn, &key, 0);
    return ret == 0 ? 0 : blocked_user_db_errno(ret);
}

status_t bdb_blocked_user_add(bdb_server srv, dbid_t sub_id,
    dbid_t user_id, BlockedUser p)
{
    assert(srv != NULL);
    assert(p != NULL);
    if (sub_id <= 0 || user_id <= 0 || blocked_user_moderator_id(p) <= 0)
        return fail(EINVAL);

    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    int cause = check_parent(srv, txn, DB_USER_USER, user_id);
    if (cause == 0)
        cause = check_parent(srv, txn, DB_USER_USER,
            blocked_user_moderator_id(p));
    if (cause == 0)
        cause = check_parent(srv, txn, DB_SUB_SUB, sub_id);
    if (cause != 0)
        return abort_blocked_user(srv, txn, cause);

    struct relation_key pair = { sub_id, user_id };
    DBT key = {0}, data = {0};
    key.data = &pair;
    key.size = sizeof pair;
    data.data = p;
    data.size = blocked_user_size();
    DB *db = bdb_server_get_db(srv, DB_SUB_BLOCKED_USERS);
    int ret = db->put(db, txn, &key, &data, DB_NOOVERWRITE);
    if (ret != 0)
        return abort_blocked_user(srv, txn, blocked_user_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}

status_t bdb_blocked_user_get(bdb_server srv, dbid_t sub_id,
    dbid_t user_id, BlockedUser p)
{
    assert(srv != NULL);
    assert(p != NULL);
    if (sub_id <= 0 || user_id <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    struct relation_key pair = { sub_id, user_id };
    struct blocked_user_tag record;
    DBT key = {0}, data = {0};
    key.data = &pair;
    key.size = sizeof pair;
    data.data = &record;
    data.ulen = blocked_user_size();
    data.flags = DB_DBT_USERMEM;
    DB *db = bdb_server_get_db(srv, DB_SUB_BLOCKED_USERS);
    int ret = db->get(db, txn, &key, &data, 0);
    if (ret != 0)
        return abort_blocked_user(srv, txn, blocked_user_db_errno(ret));
    if (data.size != blocked_user_size() || record.moderator_id <= 0
    ||  memchr(record.reason, 0, sizeof record.reason) == NULL)
        return abort_blocked_user(srv, txn, EIO);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    *p = record;
    errno = old_errno;
    return success;
}

status_t bdb_blocked_user_delete(bdb_server srv, dbid_t sub_id,
    dbid_t user_id)
{
    assert(srv != NULL);
    if (sub_id <= 0 || user_id <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    struct relation_key pair = { sub_id, user_id };
    DBT key = {0};
    key.data = &pair;
    key.size = sizeof pair;
    DB *db = bdb_server_get_db(srv, DB_SUB_BLOCKED_USERS);
    int ret = db->del(db, txn, &key, 0);
    if (ret != 0)
        return abort_blocked_user(srv, txn, blocked_user_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}

status_t bdb_blocked_user_list(bdb_server srv, bool by_sub, dbid_t id,
    dbid_t after, struct blocked_user_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(srv != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    if (id <= 0 || after < 0 || limit == 0
    ||  limit > BEEP_BLOCKED_USER_PAGE_MAX)
        return fail(EINVAL);
    int old_errno = errno;
    DB *db = bdb_server_get_db(srv,
        by_sub ? DB_BLOCKED_SUB : DB_BLOCKED_USER);
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    DBC *cursor;
    int ret = db->cursor(db, txn, &cursor, 0);
    if (ret != 0)
        return abort_blocked_user(srv, txn, blocked_user_db_errno(ret));

    // Duplicate data is the composite primary key. One component is
    // fixed by the secondary key, so after identifies the other.
    struct relation_key pair = by_sub
        ? (struct relation_key){ id, after }
        : (struct relation_key){ after, id };
    dbid_t index_key = id;
    struct blocked_user_tag record;
    DBT key = {0}, primary = {0}, data = {0};
    key.data = &index_key;
    key.size = sizeof index_key;
    key.ulen = sizeof index_key;
    key.flags = DB_DBT_USERMEM;
    primary.data = &pair;
    primary.size = sizeof pair;
    primary.ulen = sizeof pair;
    primary.flags = DB_DBT_USERMEM;
    data.data = &record;
    data.ulen = blocked_user_size();
    data.flags = DB_DBT_USERMEM;

    uint32_t op = after == 0 ? DB_SET : DB_GET_BOTH_RANGE;
    uint32_t n = 0;
    int cause = 0;
    while (n < limit) {
        ret = cursor->pget(cursor, &key, &primary, &data, op);
        if (ret == DB_NOTFOUND)
            break;
        if (ret != 0) {
            cause = blocked_user_db_errno(ret);
            break;
        }
        if (key.size != sizeof index_key || index_key != id
        ||  primary.size != sizeof pair || data.size != blocked_user_size()
        ||  pair.object_id <= 0 || pair.user_id <= 0
        ||  record.moderator_id <= 0
        ||  memchr(record.reason, 0, sizeof record.reason) == NULL
        ||  (by_sub ? pair.object_id : pair.user_id) != id) {
            cause = EIO;
            break;
        }
        op = DB_NEXT_DUP;
        // DB_GET_BOTH_RANGE is inclusive; our continuation is exclusive.
        if ((by_sub ? pair.user_id : pair.object_id) == after)
            continue;
        entries[n].sub_id = pair.object_id;
        entries[n].user_id = pair.user_id;
        entries[n].created = blocked_user_created(&record);
        entries[n].moderator_id = blocked_user_moderator_id(&record);
        entries[n].expires = blocked_user_expires(&record);
        memcpy(entries[n].reason, record.reason, sizeof record.reason);
        n++;
    }
    ret = cursor->close(cursor);
    if (ret != 0 && cause == 0)
        cause = blocked_user_db_errno(ret);
    if (cause != 0)
        return abort_blocked_user(srv, txn, cause);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    *count = n;
    errno = old_errno;
    return success;
}

status_t bdb_blocked_user_change(bdb_server srv, uint16_t request,
    dbid_t sub_id, dbid_t user_id, timestamp expires, const char *reason)
{
    assert(srv != NULL);
    assert(request == BEEP_BLOCKED_USER_UPDATE_EXPIRES
        || request == BEEP_BLOCKED_USER_UPDATE_REASON);
    assert(request != BEEP_BLOCKED_USER_UPDATE_REASON || reason != NULL);
    if (sub_id <= 0 || user_id <= 0
    ||  (request == BEEP_BLOCKED_USER_UPDATE_REASON
        && strlen(reason) > TEXT_MAX))
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    struct relation_key pair = { sub_id, user_id };
    struct blocked_user_tag record;
    DBT key = {0}, data = {0};
    key.data = &pair;
    key.size = sizeof pair;
    data.data = &record;
    data.ulen = blocked_user_size();
    data.flags = DB_DBT_USERMEM;
    DB *db = bdb_server_get_db(srv, DB_SUB_BLOCKED_USERS);
    int ret = db->get(db, txn, &key, &data, DB_RMW);
    if (ret != 0)
        return abort_blocked_user(srv, txn, blocked_user_db_errno(ret));
    if (data.size != blocked_user_size())
        return abort_blocked_user(srv, txn, EIO);
    if (request == BEEP_BLOCKED_USER_UPDATE_EXPIRES)
        blocked_user_set_expires(&record, expires);
    else {
        memset(record.reason, 0, sizeof record.reason);
        blocked_user_set_reason(&record, reason);
    }
    ret = db->put(db, txn, &key, &data, 0);
    if (ret != 0)
        return abort_blocked_user(srv, txn, blocked_user_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}
