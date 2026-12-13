#include <assert.h>
#include <errno.h>

#include <db_moderator.h>
#include <beep_moderator_internal.h>
#include <beep_relation_key.h>

static int moderator_db_errno(int ret)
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

static status_t abort_moderator(bdb_server srv, DB_TXN *txn, int cause)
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
    return ret == 0 ? 0 : moderator_db_errno(ret);
}

status_t bdb_moderator_add(bdb_server srv, dbid_t sub_id,
    dbid_t user_id, Moderator p)
{
    assert(srv != NULL);
    assert(p != NULL);
    if (sub_id <= 0 || user_id <= 0)
        return fail(EINVAL);

    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    int cause = check_parent(srv, txn, DB_USER_USER, user_id);
    if (cause == 0)
        cause = check_parent(srv, txn, DB_SUB_SUB, sub_id);
    if (cause != 0)
        return abort_moderator(srv, txn, cause);

    struct relation_key pair = { sub_id, user_id };
    DBT key = {0}, data = {0};
    key.data = &pair;
    key.size = sizeof pair;
    data.data = p;
    data.size = moderator_size();
    DB *db = bdb_server_get_db(srv, DB_SUB_MODERATORS);
    int ret = db->put(db, txn, &key, &data, DB_NOOVERWRITE);
    if (ret != 0)
        return abort_moderator(srv, txn, moderator_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}

status_t bdb_moderator_get(bdb_server srv, dbid_t sub_id,
    dbid_t user_id, Moderator p)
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
    struct moderator_tag record;
    DBT key = {0}, data = {0};
    key.data = &pair;
    key.size = sizeof pair;
    data.data = &record;
    data.ulen = moderator_size();
    data.flags = DB_DBT_USERMEM;
    DB *db = bdb_server_get_db(srv, DB_SUB_MODERATORS);
    int ret = db->get(db, txn, &key, &data, 0);
    if (ret != 0)
        return abort_moderator(srv, txn, moderator_db_errno(ret));
    if (data.size != moderator_size())
        return abort_moderator(srv, txn, EIO);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    *p = record;
    errno = old_errno;
    return success;
}

status_t bdb_moderator_delete(bdb_server srv, dbid_t sub_id,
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
    DB *db = bdb_server_get_db(srv, DB_SUB_MODERATORS);
    int ret = db->del(db, txn, &key, 0);
    if (ret != 0)
        return abort_moderator(srv, txn, moderator_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}

status_t bdb_moderator_list(bdb_server srv, bool by_sub, dbid_t id,
    dbid_t after, struct moderator_entry *entries,
    uint32_t limit, uint32_t *count)
{
    assert(srv != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    if (id <= 0 || after < 0 || limit == 0
    ||  limit > BEEP_MODERATOR_PAGE_MAX)
        return fail(EINVAL);
    int old_errno = errno;
    DB *db = bdb_server_get_db(srv,
        by_sub ? DB_MODERATOR_SUB : DB_MODERATOR_USER);
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    DBC *cursor;
    int ret = db->cursor(db, txn, &cursor, 0);
    if (ret != 0)
        return abort_moderator(srv, txn, moderator_db_errno(ret));

    // Duplicate data is the composite primary key. One component is
    // fixed by the secondary key, so after identifies the other.
    struct relation_key pair = by_sub
        ? (struct relation_key){ id, after }
        : (struct relation_key){ after, id };
    dbid_t index_key = id;
    struct moderator_tag record;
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
    data.ulen = moderator_size();
    data.flags = DB_DBT_USERMEM;

    uint32_t op = after == 0 ? DB_SET : DB_GET_BOTH_RANGE;
    uint32_t n = 0;
    int cause = 0;
    while (n < limit) {
        ret = cursor->pget(cursor, &key, &primary, &data, op);
        if (ret == DB_NOTFOUND)
            break;
        if (ret != 0) {
            cause = moderator_db_errno(ret);
            break;
        }
        if (key.size != sizeof index_key || index_key != id
        ||  primary.size != sizeof pair || data.size != moderator_size()
        ||  pair.object_id <= 0 || pair.user_id <= 0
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
        entries[n].created = moderator_created(&record);
        entries[n].permissions = moderator_permissions(&record);
        n++;
    }
    ret = cursor->close(cursor);
    if (ret != 0 && cause == 0)
        cause = moderator_db_errno(ret);
    if (cause != 0)
        return abort_moderator(srv, txn, cause);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    *count = n;
    errno = old_errno;
    return success;
}

status_t bdb_moderator_update_permissions(bdb_server srv, dbid_t sub_id,
    dbid_t user_id, uint32_t set, uint32_t clear)
{
    assert(srv != NULL);
    if (sub_id <= 0 || user_id <= 0 || (set & clear) != 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    struct relation_key pair = { sub_id, user_id };
    struct moderator_tag record;
    DBT key = {0}, data = {0};
    key.data = &pair;
    key.size = sizeof pair;
    data.data = &record;
    data.ulen = moderator_size();
    data.flags = DB_DBT_USERMEM;
    DB *db = bdb_server_get_db(srv, DB_SUB_MODERATORS);
    int ret = db->get(db, txn, &key, &data, DB_RMW);
    if (ret != 0)
        return abort_moderator(srv, txn, moderator_db_errno(ret));
    if (data.size != moderator_size())
        return abort_moderator(srv, txn, EIO);
    moderator_set_permissions(&record,
        (moderator_permissions(&record) | set) & ~clear);
    ret = db->put(db, txn, &key, &data, 0);
    if (ret != 0)
        return abort_moderator(srv, txn, moderator_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}
