#include <assert.h>
#include <errno.h>
#include <string.h>

#include <db_sub.h>
#include <beep_sub_internal.h>

static int sub_db_errno(int ret)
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

static status_t abort_sub(bdb_server srv, DB_TXN *txn, int cause)
{
    assert(srv != NULL);
    assert(txn != NULL);
    assert(cause != 0);
    if (!bdb_server_rollback(srv, txn))
        cause = EIO;
    return fail(cause);
}

static int unique_name(bdb_server srv, DB_TXN *txn, const char *name)
{
    assert(srv != NULL);
    assert(txn != NULL);
    assert(name != NULL);
    assert(name[0] != '\0' && strlen(name) <= NAME_MAX);
    DB *db = bdb_server_get_db(srv, DB_SUB_NAME);
    DBT key = {0};
    key.data = (void *)name;
    key.size = (uint32_t)strlen(name) + 1;
    int ret = db->exists(db, txn, &key, DB_RMW);
    if (ret == DB_NOTFOUND)
        return 0;
    return ret == 0 ? EEXIST : sub_db_errno(ret);
}

static int load_sub(DB *db, DB_TXN *txn, dbid_t id, Sub p,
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
    data.ulen = sub_size();
    data.flags = DB_DBT_USERMEM;
    int ret = db->get(db, txn, &key, &data, flags);
    if (ret != 0)
        return sub_db_errno(ret);
    if (data.size != sub_size() || sub_id(p) != id)
        return EIO;
    return 0;
}

status_t bdb_sub_add(bdb_server srv, Sub p)
{
    assert(srv != NULL);
    assert(p != NULL);
    if (sub_id(p) != 0 || sub_creator_id(p) <= 0
    ||  sub_name(p)[0] == '\0')
        return fail(EINVAL);

    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    // Verify the creator within the transaction. The FK also enforces it.
    DB *users = bdb_server_get_db(srv, DB_USER_USER);
    dbid_t creator = sub_creator_id(p);
    DBT creator_key = {0};
    creator_key.data = &creator;
    creator_key.size = sizeof creator;
    int ret = users->exists(users, txn, &creator_key, 0);
    if (ret != 0)
        return abort_sub(srv, txn, sub_db_errno(ret));
    int cause = unique_name(srv, txn, sub_name(p));
    if (cause != 0)
        return abort_sub(srv, txn, cause);

    DB_SEQUENCE *seq = bdb_server_get_sequence(srv, DB_SUB_SEQUENCE);
    db_seq_t next;
    ret = seq->get(seq, NULL, 1, &next, 0);
    if (ret != 0)
        return abort_sub(srv, txn, sub_db_errno(ret));
    if (next <= 0)
        return abort_sub(srv, txn, EIO);
    struct sub_tag record = *p;
    sub_set_id(&record, (dbid_t)next);
    dbid_t id = sub_id(&record);
    DB *db = bdb_server_get_db(srv, DB_SUB_SUB);
    DBT key = {0}, data = {0};
    key.data = &id;
    key.size = sizeof id;
    data.data = &record;
    data.size = sub_size();
    ret = db->put(db, txn, &key, &data, DB_NOOVERWRITE);
    if (ret != 0)
        return abort_sub(srv, txn, sub_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    sub_set_id(p, id);
    errno = old_errno;
    return success;
}

status_t bdb_sub_get_by_id(bdb_server srv, dbid_t id, Sub p)
{
    assert(srv != NULL);
    assert(p != NULL);
    if (id <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DB *db = bdb_server_get_db(srv, DB_SUB_SUB);
    struct sub_tag record;
    int cause = load_sub(db, txn, id, &record, 0);
    if (cause != 0)
        return abort_sub(srv, txn, cause);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    *p = record;
    errno = old_errno;
    return success;
}

status_t bdb_sub_get_by_name(bdb_server srv, const char *name, Sub p)
{
    assert(srv != NULL);
    assert(name != NULL);
    assert(p != NULL);
    size_t n = strlen(name);
    if (n == 0 || n > NAME_MAX)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DB *db = bdb_server_get_db(srv, DB_SUB_NAME);
    struct sub_tag record;
    dbid_t id;
    DBT key = {0}, pkey = {0}, data = {0};
    key.data = (void *)name;
    key.size = (uint32_t)n + 1;
    pkey.data = &id;
    pkey.ulen = sizeof id;
    pkey.flags = DB_DBT_USERMEM;
    data.data = &record;
    data.ulen = sub_size();
    data.flags = DB_DBT_USERMEM;
    int ret = db->pget(db, txn, &key, &pkey, &data, 0);
    if (ret != 0)
        return abort_sub(srv, txn, sub_db_errno(ret));
    if (pkey.size != sizeof id || data.size != sub_size()
    ||  id <= 0 || sub_id(&record) != id)
        return abort_sub(srv, txn, EIO);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    *p = record;
    errno = old_errno;
    return success;
}

status_t bdb_sub_change(bdb_server srv, uint16_t request, dbid_t id,
    const char *val, uint32_t set, uint32_t clear)
{
    assert(srv != NULL);
    assert(request >= BEEP_SUB_UPDATE_NAME
        && request <= BEEP_SUB_UPDATE_FLAGS);
    assert(request == BEEP_SUB_UPDATE_FLAGS || val != NULL);
    if (id <= 0)
        return fail(EINVAL);
    if (request != BEEP_SUB_UPDATE_FLAGS) {
        size_t n = strlen(val);
        if (request == BEEP_SUB_UPDATE_NAME ? (n == 0 || n > NAME_MAX)
                                          : n > TEXT_MAX)
            return fail(EINVAL);
    } else if ((set & clear) != 0)
        return fail(EINVAL);

    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DB *db = bdb_server_get_db(srv, DB_SUB_SUB);
    struct sub_tag record;
    int cause = load_sub(db, txn, id, &record, DB_RMW);
    if (cause != 0)
        return abort_sub(srv, txn, cause);
    switch (request) {
        case BEEP_SUB_UPDATE_NAME:
            if (strcmp(sub_name(&record), val) != 0) {
                cause = unique_name(srv, txn, val);
                if (cause != 0)
                    return abort_sub(srv, txn, cause);
                memset(record.name, 0, sizeof record.name);
                sub_set_name(&record, val);
            }
            break;
        case BEEP_SUB_UPDATE_TITLE:
            memset(record.title, 0, sizeof record.title);
            sub_set_title(&record, val);
            break;
        case BEEP_SUB_UPDATE_DESCRIPTION:
            memset(record.description, 0, sizeof record.description);
            sub_set_description(&record, val);
            break;
        case BEEP_SUB_UPDATE_FLAGS:
            sub_set_flags(&record, (sub_flags(&record) | set) & ~clear);
            break;
        default:
            return abort_sub(srv, txn, EINVAL);
    }
    DBT key = {0}, data = {0};
    key.data = &id;
    key.size = sizeof id;
    data.data = &record;
    data.size = sub_size();
    int ret = db->put(db, txn, &key, &data, 0);
    if (ret != 0)
        return abort_sub(srv, txn, sub_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}

status_t bdb_sub_delete(bdb_server srv, dbid_t id)
{
    assert(srv != NULL);
    if (id <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DB *db = bdb_server_get_db(srv, DB_SUB_SUB);
    DBT key = {0};
    key.data = &id;
    key.size = sizeof id;
    int ret = db->del(db, txn, &key, 0);
    if (ret != 0)
        return abort_sub(srv, txn, sub_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}
