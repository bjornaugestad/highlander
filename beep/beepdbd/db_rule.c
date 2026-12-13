#include <assert.h>
#include <errno.h>
#include <string.h>

#include <db_rule.h>
#include <beep_rule_internal.h>

static int rule_db_errno(int ret)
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

static status_t abort_rule(bdb_server srv, DB_TXN *txn, int cause)
{
    assert(srv != NULL);
    assert(txn != NULL);
    assert(cause != 0);
    if (!bdb_server_rollback(srv, txn))
        cause = EIO;
    return fail(cause);
}

static int load_rule(DB *db, DB_TXN *txn, dbid_t id, Rule p,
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
    data.ulen = rule_size();
    data.flags = DB_DBT_USERMEM;
    int ret = db->get(db, txn, &key, &data, flags);
    if (ret != 0)
        return rule_db_errno(ret);
    if (data.size != rule_size() || rule_id(p) != id)
        return EIO;
    return 0;
}

status_t bdb_rule_add(bdb_server srv, Rule p)
{
    assert(srv != NULL);
    assert(p != NULL);
    if (rule_id(p) != 0 || rule_sub_id(p) <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DB *subs = bdb_server_get_db(srv, DB_SUB_SUB);
    dbid_t sub_id = rule_sub_id(p);
    DBT parent = {0};
    parent.data = &sub_id;
    parent.size = sizeof sub_id;
    int ret = subs->exists(subs, txn, &parent, 0);
    if (ret != 0)
        return abort_rule(srv, txn, rule_db_errno(ret));
    DB_SEQUENCE *seq = bdb_server_get_sequence(srv, DB_RULE_SEQUENCE);
    db_seq_t next;
    ret = seq->get(seq, NULL, 1, &next, 0);
    if (ret != 0)
        return abort_rule(srv, txn, rule_db_errno(ret));
    if (next <= 0)
        return abort_rule(srv, txn, EIO);
    struct rule_tag record = *p;
    rule_set_id(&record, (dbid_t)next);
    dbid_t id = rule_id(&record);
    DB *db = bdb_server_get_db(srv, DB_SUB_RULES);
    DBT key = {0}, data = {0};
    key.data = &id;
    key.size = sizeof id;
    data.data = &record;
    data.size = rule_size();
    ret = db->put(db, txn, &key, &data, DB_NOOVERWRITE);
    if (ret != 0)
        return abort_rule(srv, txn, rule_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    rule_set_id(p, id);
    errno = old_errno;
    return success;
}

status_t bdb_rule_get_by_id(bdb_server srv, dbid_t id, Rule p)
{
    assert(srv != NULL);
    assert(p != NULL);
    if (id <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DB *db = bdb_server_get_db(srv, DB_SUB_RULES);
    struct rule_tag record;
    int cause = load_rule(db, txn, id, &record, 0);
    if (cause != 0)
        return abort_rule(srv, txn, cause);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    *p = record;
    errno = old_errno;
    return success;
}

status_t bdb_rule_change(bdb_server srv, uint16_t request, dbid_t id,
    const char *val, uint32_t position)
{
    assert(srv != NULL);
    assert(request == BEEP_RULE_UPDATE_TEXT
        || request == BEEP_RULE_UPDATE_POSITION);
    assert(request != BEEP_RULE_UPDATE_TEXT || val != NULL);
    if (id <= 0 || (request == BEEP_RULE_UPDATE_TEXT
        && strlen(val) > TEXT_MAX))
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DB *db = bdb_server_get_db(srv, DB_SUB_RULES);
    struct rule_tag record;
    int cause = load_rule(db, txn, id, &record, DB_RMW);
    if (cause != 0)
        return abort_rule(srv, txn, cause);
    if (request == BEEP_RULE_UPDATE_TEXT) {
        memset(record.text, 0, sizeof record.text);
        rule_set_text(&record, val);
    } else
        rule_set_position(&record, position);
    DBT key = {0}, data = {0};
    key.data = &id;
    key.size = sizeof id;
    data.data = &record;
    data.size = rule_size();
    int ret = db->put(db, txn, &key, &data, 0);
    if (ret != 0)
        return abort_rule(srv, txn, rule_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}

status_t bdb_rule_delete(bdb_server srv, dbid_t id)
{
    assert(srv != NULL);
    if (id <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DB *db = bdb_server_get_db(srv, DB_SUB_RULES);
    DBT key = {0};
    key.data = &id;
    key.size = sizeof id;
    int ret = db->del(db, txn, &key, 0);
    if (ret != 0)
        return abort_rule(srv, txn, rule_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}

// Close the cursor and transaction before returning a page to the wire.
status_t bdb_rule_list_by_sub(bdb_server srv, dbid_t sub_id, dbid_t after,
    Rule records, uint32_t limit, uint32_t *count)
{
    assert(srv != NULL);
    assert(records != NULL);
    assert(count != NULL);
    if (sub_id <= 0 || after < 0 || limit == 0
    ||  limit > BEEP_RULE_PAGE_MAX)
        return fail(EINVAL);
    int old_errno = errno;
    DB *db = bdb_server_get_db(srv, DB_RULE_SUB);
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DBC *cursor;
    int ret = db->cursor(db, txn, &cursor, 0);
    if (ret != 0)
        return abort_rule(srv, txn, rule_db_errno(ret));
    dbid_t id = after, index_key = sub_id;
    DBT primary = {0}, key = {0}, data = {0};
    primary.data = &id;
    primary.size = sizeof id;
    primary.ulen = sizeof id;
    primary.flags = DB_DBT_USERMEM;
    key.data = &index_key;
    key.size = sizeof index_key;
    key.ulen = sizeof index_key;
    key.flags = DB_DBT_USERMEM;
    data.ulen = rule_size();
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
            cause = rule_db_errno(ret);
            break;
        }
        if (key.size != sizeof index_key || index_key != sub_id
        ||  primary.size != sizeof id || id <= 0
        ||  data.size != rule_size() || records[n].id != id
        ||  records[n].sub_id != sub_id) {
            cause = EIO;
            break;
        }
        op = DB_NEXT_DUP;
        if (id != after)
            n++;
    }
    ret = cursor->close(cursor);
    if (ret != 0 && cause == 0)
        cause = rule_db_errno(ret);
    if (cause != 0)
        return abort_rule(srv, txn, cause);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    *count = n;
    errno = old_errno;
    return success;
}
