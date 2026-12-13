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

    if (user_id(u) != 0)
        return false;

    return true;
}

// Translate BDB errors at the storage boundary.
static int user_db_errno(int ret)
{
    switch (ret) {
        case DB_KEYEXIST:       return EEXIST;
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

status_t bdb_user_add(bdb_server srv, User u)
{
    assert(u != NULL);

    if (!user_valid_for_insert(u))
        return fail(EINVAL);

    DB *dbp = bdb_server_get_db(srv, DB_USER_USER);
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    int cause = check_unique(srv, txn, DB_USER_NAME, user_name(u));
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

