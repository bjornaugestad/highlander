#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <bdb_server.h>
#include <db_user.h>
#include <beep_user_internal.h>

int get_user_name(DB *dbnamep, const DBT *pkey, const DBT *pdata, DBT *namep_key)
{
    assert(dbnamep != NULL);
    assert(pkey != NULL);
    assert(pdata != NULL);
    assert(namep_key != NULL);

    User u = pdata->data;
    memset(namep_key, 0, sizeof *namep_key);

    char *name = (char *)user_name(u);
    namep_key->data = name;
    namep_key->size = (uint32_t)strlen(name) + 1;

    (void)dbnamep;
    (void)pkey;
    return 0;
}

int get_user_nick(DB *dbnickp, const DBT *pkey, const DBT *pdata, DBT *nickp_key)
{
    assert(dbnickp != NULL);
    assert(pkey != NULL);
    assert(pdata != NULL);
    assert(nickp_key != NULL);

    User u = pdata->data;
    memset(nickp_key, 0, sizeof *nickp_key);

    char *nick = (char *)user_nick(u);
    nickp_key->data = nick;
    nickp_key->size = (uint32_t)strlen(nick) + 1;

    (void)dbnickp;
    (void)pkey;
    return 0;
}

int get_user_email(DB *dbemailp, const DBT *pkey, const DBT *pdata, DBT *emailp_key)
{
    assert(dbemailp != NULL);
    assert(pkey != NULL);
    assert(pdata != NULL);
    assert(emailp_key != NULL);

    User u = pdata->data;
    memset(emailp_key, 0, sizeof *emailp_key);

    char *email = (char *)user_email(u);
    emailp_key->data = email;
    emailp_key->size = (uint32_t)strlen(email) + 1;

    (void)dbemailp;
    (void)pkey;
    return 0;
}



// Storage invariants: unassigned id and nonempty secondary keys.
static bool user_valid_for_insert(User u)
{
    assert(u != NULL);
    if (strlen(user_name(u)) == 0
    ||  strlen(user_nick(u)) == 0
    ||  strlen(user_email(u)) == 0)
        return false;

    if (user_id(u) != 0 || user_recommended_by_user(u) < 0)
        return false;

    return true;
}

// Translate BDB errors at the storage boundary.
static int user_db_errno(int ret)
{
    assert(ret != 0);

    switch (ret) {
        case DB_KEYEXIST:       return EEXIST;
        case DB_NOTFOUND:       return ENOENT;
        case DB_FOREIGN_CONFLICT: return EBUSY;
        case DB_LOCK_DEADLOCK:
        case DB_LOCK_NOTGRANTED: return EAGAIN;
        default:                return EIO;
    }
}

// BDB 5.3 may return EINVAL for duplicate secondary keys. Check
// under the same transaction, retaining the uniqueness constraints.
static int check_unique(bdb_server srv, DB_TXN *txn, int index,
    const char *value)
{
    assert(srv != NULL);
    assert(txn != NULL);
    assert(index == DB_USER_NAME || index == DB_USER_NICK
        || index == DB_USER_EMAIL);
    assert(value != NULL);

    DB *db = bdb_server_get_db(srv, index);
    DBT key = {0};
    key.data = (void *)value;
    key.size = (uint32_t)strlen(value) + 1;

    int ret = db->exists(db, txn, &key, DB_RMW);
    if (ret == DB_NOTFOUND)
        return 0;
    if (ret == 0)
        return EEXIST;
    return user_db_errno(ret);
}

static int load_user(DB *db, DB_TXN *txn, dbid_t id, User u,
    uint32_t flags);

status_t bdb_user_add(bdb_server srv, User u)
{
    assert(srv != NULL);
    assert(u != NULL);

    if (!user_valid_for_insert(u))
        return fail(EINVAL);

    DB *dbp = bdb_server_get_db(srv, DB_USER_USER);
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    int cause = 0;
    dbid_t recommender = user_recommended_by_user(u);
    if (recommender != 0) {
        struct user_tag record;
        cause = load_user(dbp, txn, recommender, &record, 0);
        if (cause != 0)
            goto err;
    }

    cause = check_unique(srv, txn, DB_USER_NAME, user_name(u));
    if (cause == 0)
        cause = check_unique(srv, txn, DB_USER_NICK, user_nick(u));
    if (cause == 0)
        cause = check_unique(srv, txn, DB_USER_EMAIL, user_email(u));
    if (cause != 0)
        goto err;

    DB_SEQUENCE *seq = bdb_server_get_sequence(srv, DB_USER_SEQUENCE);
    db_seq_t dbid;
    int ret = seq->get(seq, NULL /* txn */, 1, &dbid, 0);
    if (ret != 0) {
        cause = user_db_errno(ret);
        goto err;
    }
    if (dbid <= 0) {
        cause = EIO;
        goto err;
    }

    // Preserve the caller's record until the transaction commits.
    struct user_tag record = *u;
    user_set_id(&record, (dbid_t)dbid);

    DBT key = {0}, data = {0};
    key.data = &dbid;
    key.size = sizeof dbid;
    data.data = &record;
    data.size = user_size();
    ret = dbp->put(dbp, txn, &key, &data, DB_NOOVERWRITE);
    if (ret != 0) {
        cause = user_db_errno(ret);
        goto err;
    }

    if (bdb_server_commit(srv, txn) != success)
        return fail(EIO);

    user_set_id(u, (dbid_t)dbid);
    return success;

err:
    if (bdb_server_rollback(srv, txn) != success)
        cause = EIO;
    return fail(cause);
}

// Read into caller-owned, correctly aligned storage. BDB checks ulen.
static int load_user(DB *db, DB_TXN *txn, dbid_t id, User u,
    uint32_t flags)
{
    assert(db != NULL);
    assert(txn != NULL);
    assert(id > 0);
    assert(u != NULL);
    assert(flags == 0 || flags == DB_RMW);

    DBT key = {0}, data = {0};
    key.data = &id;
    key.size = sizeof id;
    data.data = u;
    data.ulen = user_size();
    data.flags = DB_DBT_USERMEM;

    int ret = db->get(db, txn, &key, &data, flags);
    if (ret == DB_NOTFOUND)
        return ENOENT;
    if (ret != 0)
        return user_db_errno(ret);
    if (data.size != user_size() || user_id(u) != id)
        return EIO;
    return 0;
}

static status_t abort_user(bdb_server srv, DB_TXN *txn, int cause)
{
    assert(srv != NULL);
    assert(txn != NULL);
    assert(cause != 0);

    if (!bdb_server_rollback(srv, txn))
        cause = EIO;
    return fail(cause);
}

status_t bdb_user_get_by_id(bdb_server srv, dbid_t id, User u)
{
    assert(srv != NULL);
    assert(u != NULL);

    if (id <= 0)
        return fail(EINVAL);

    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    struct user_tag record;
    DB *db = bdb_server_get_db(srv, DB_USER_USER);
    int cause = load_user(db, txn, id, &record, 0);
    if (cause != 0)
        return abort_user(srv, txn, cause);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);

    *u = record;
    errno = old_errno;
    return success;
}

// Fetch the primary key and record from a unique secondary index.
static status_t get_by_key(bdb_server srv, int index, const char *val,
    size_t maxlen, User u)
{
    assert(srv != NULL);
    assert(index == DB_USER_NAME || index == DB_USER_NICK
        || index == DB_USER_EMAIL);
    assert(val != NULL);
    assert(maxlen > 0 && maxlen <= EMAIL_MAX);
    assert(u != NULL);

    size_t n = strlen(val);
    if (n == 0 || n > maxlen)
        return fail(EINVAL);

    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    DB *db = bdb_server_get_db(srv, index);
    struct user_tag record;
    dbid_t id;
    DBT key = {0}, pkey = {0}, data = {0};
    key.data = (void *)val;
    key.size = (uint32_t)n + 1;
    pkey.data = &id;
    pkey.ulen = sizeof id;
    pkey.flags = DB_DBT_USERMEM;
    data.data = &record;
    data.ulen = user_size();
    data.flags = DB_DBT_USERMEM;

    int ret = db->pget(db, txn, &key, &pkey, &data, 0);
    if (ret != 0)
        return abort_user(srv, txn, user_db_errno(ret));
    if (pkey.size != sizeof id || data.size != user_size()
    ||  id <= 0 || user_id(&record) != id)
        return abort_user(srv, txn, EIO);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);

    *u = record;
    errno = old_errno;
    return success;
}

status_t bdb_user_get_by_name(bdb_server srv, const char *val, User u)
{
    assert(srv != NULL);
    assert(val != NULL);
    assert(u != NULL);

    return get_by_key(srv, DB_USER_NAME, val, NAME_MAX, u);
}

status_t bdb_user_get_by_nick(bdb_server srv, const char *val, User u)
{
    assert(srv != NULL);
    assert(val != NULL);
    assert(u != NULL);

    return get_by_key(srv, DB_USER_NICK, val, NICK_MAX, u);
}

status_t bdb_user_get_by_email(bdb_server srv, const char *val, User u)
{
    assert(srv != NULL);
    assert(val != NULL);
    assert(u != NULL);

    return get_by_key(srv, DB_USER_EMAIL, val, EMAIL_MAX, u);
}

status_t bdb_user_delete(bdb_server srv, dbid_t id)
{
    assert(srv != NULL);

    if (id <= 0)
        return fail(EINVAL);

    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    DB *db = bdb_server_get_db(srv, DB_USER_USER);
    DBT key = {0};
    key.data = &id;
    key.size = sizeof id;
    int ret = db->del(db, txn, &key, 0);
    if (ret != 0)
        return abort_user(srv, txn, user_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);

    errno = old_errno;
    return success;
}

// Read a bounded page in the existing B-tree key order. Cursors and
// transactions are closed before any network writes take place.
status_t bdb_user_list(bdb_server srv, dbid_t recommender, dbid_t after,
    User records, uint32_t limit, uint32_t *count)
{
    assert(srv != NULL);
    assert(records != NULL);
    assert(count != NULL);

    if (recommender < 0 || after < 0 || limit == 0
    ||  limit > BEEP_USER_PAGE_MAX)
        return fail(EINVAL);

    int old_errno = errno;
    bool secondary = recommender != 0;
    DB *db = bdb_server_get_db(srv,
        secondary ? DB_USER_RECOMMENDER : DB_USER_USER);
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    DBC *cursor;
    int ret = db->cursor(db, txn, &cursor, 0);
    if (ret != 0)
        return abort_user(srv, txn, user_db_errno(ret));

    dbid_t id = after;
    dbid_t index_key = recommender;
    DBT primary = {0}, key = {0}, data = {0};
    primary.data = &id;
    primary.size = sizeof id;
    primary.ulen = sizeof id;
    primary.flags = DB_DBT_USERMEM;
    key.data = &index_key;
    key.size = sizeof index_key;
    key.ulen = sizeof index_key;
    key.flags = DB_DBT_USERMEM;
    data.ulen = user_size();
    data.flags = DB_DBT_USERMEM;

    uint32_t op = secondary
        ? (after == 0 ? DB_SET : DB_GET_BOTH_RANGE)
        : (after == 0 ? DB_FIRST : DB_SET_RANGE);
    uint32_t n = 0;
    int cause = 0;
    while (n < limit) {
        data.data = &records[n];
        ret = secondary ? cursor->pget(cursor, &key, &primary, &data, op)
            : cursor->get(cursor, &primary, &data, op);
        if (ret == DB_NOTFOUND)
            break;
        if (ret != 0) {
            cause = user_db_errno(ret);
            break;
        }
        if (primary.size != sizeof id || id <= 0
        ||  data.size != user_size() || records[n].id != id
        ||  (secondary && (key.size != sizeof index_key
            || index_key != recommender
            || records[n].recommended_by_user != recommender))) {
            cause = EIO;
            break;
        }
        op = secondary ? DB_NEXT_DUP : DB_NEXT;
        // Range lookup is inclusive; the public continuation is exclusive.
        if (id != after)
            n++;
    }

    ret = cursor->close(cursor);
    if (ret != 0 && cause == 0)
        cause = user_db_errno(ret);
    if (cause != 0)
        return abort_user(srv, txn, cause);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);

    *count = n;
    errno = old_errno;
    return success;
}

static int change_key(bdb_server srv, DB_TXN *txn, int index,
    char *dest, size_t size, const char *val)
{
    assert(srv != NULL);
    assert(txn != NULL);
    assert(index == DB_USER_NAME || index == DB_USER_NICK
        || index == DB_USER_EMAIL);
    assert(dest != NULL);
    assert(size > 0);
    assert(val != NULL);

    size_t n = strlen(val);
    if (n == 0 || n >= size)
        return EINVAL;
    if (strcmp(dest, val) == 0)
        return 0;

    int cause = check_unique(srv, txn, index, val);
    if (cause != 0)
        return cause;

    memset(dest, 0, size);
    memcpy(dest, val, n + 1);
    return 0;
}

static int apply_change(bdb_server srv, DB_TXN *txn, User u,
    const struct user_change *c)
{
    assert(srv != NULL);
    assert(txn != NULL);
    assert(u != NULL);
    assert(c != NULL);

    switch (c->request) {
        case BEEP_USER_UPDATE_NAME:
            return change_key(srv, txn, DB_USER_NAME,
                u->name, sizeof u->name, c->text);
        case BEEP_USER_UPDATE_NICK:
            return change_key(srv, txn, DB_USER_NICK,
                u->nick, sizeof u->nick, c->text);
        case BEEP_USER_UPDATE_EMAIL:
            return change_key(srv, txn, DB_USER_EMAIL,
                u->email, sizeof u->email, c->text);
        case BEEP_USER_UPDATE_DELETED:
            user_set_deleted(u, c->when);
            break;
        case BEEP_USER_UPDATE_CANNOT_LOG_IN_UNTIL:
            user_set_cannot_log_in_until(u, c->when);
            break;
        case BEEP_USER_UPDATE_CANNOT_POST_UNTIL:
            user_set_cannot_post_until(u, c->when);
            break;
        case BEEP_USER_UPDATE_CANNOT_MODERATE_UNTIL:
            user_set_cannot_moderate_until(u, c->when);
            break;
        case BEEP_USER_UPDATE_CANNOT_METAMODERATE_UNTIL:
            user_set_cannot_metamoderate_until(u, c->when);
            break;
        case BEEP_USER_UPDATE_CANNOT_RECOMMEND_UNTIL:
            user_set_cannot_recommend_until(u, c->when);
            break;
        case BEEP_USER_UPDATE_GHOSTED_UNTIL:
            user_set_ghosted_until(u, c->when);
            break;
        case BEEP_USER_UPDATE_FLAGS:
            if ((c->set_flags & c->clear_flags) != 0)
                return EINVAL;
            u->flags = (u->flags | c->set_flags) & ~c->clear_flags;
            break;
        case BEEP_USER_UPDATE_MODPOINTS:
            user_set_modpoints(u, c->points);
            user_set_modpoints_expire(u, c->when);
            break;
        default:
            return EINVAL;
    }
    return 0;
}

// Every change starts from the current record, never a caller snapshot.
status_t bdb_user_change(bdb_server srv, const struct user_change *c)
{
    assert(srv != NULL);
    assert(c != NULL);

    if (c->id <= 0)
        return fail(EINVAL);

    int old_errno = errno;
    DB *db = bdb_server_get_db(srv, DB_USER_USER);
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    struct user_tag record;
    int cause = load_user(db, txn, c->id, &record, DB_RMW);
    if (cause == 0)
        cause = apply_change(srv, txn, &record, c);
    if (cause != 0)
        return abort_user(srv, txn, cause);

    dbid_t id = c->id;
    DBT key = {0}, data = {0};
    key.data = &id;
    key.size = sizeof id;
    data.data = &record;
    data.size = user_size();
    int ret = db->put(db, txn, &key, &data, 0);
    if (ret != 0)
        return abort_user(srv, txn, user_db_errno(ret));
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);

    errno = old_errno;
    return success;
}
