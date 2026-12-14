#include <assert.h>
#include <errno.h>
#include <string.h>

#include <db_post_vote.h>
#include <beep_vote_internal.h>
#include <beep_post_internal.h>
#include <beep_user_internal.h>
#include <beep_relation_key.h>

static int post_vote_db_errno(int ret)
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

static status_t abort_post_vote(bdb_server srv, DB_TXN *txn, int cause)
{
    assert(srv != NULL);
    assert(txn != NULL);
    assert(cause != 0);
    if (!bdb_server_rollback(srv, txn))
        cause = EIO;
    return fail(cause);
}

static bool valid_vote(Vote p)
{
    assert(p != NULL);
    return (p->upvotes == 1 && p->downvotes == 0)
        || (p->upvotes == 0 && p->downvotes == 1);
}

// Apply the difference between two binary contributions.
static bool change_count(uint64_t *count, int32_t old, int32_t new)
{
    assert(count != NULL);
    assert(old == 0 || old == 1);
    assert(new == 0 || new == 1);
    if (old > new) {
        if (*count == 0)
            return false;
        --*count;
    } else if (old < new) {
        if (*count == UINT64_MAX)
            return false;
        ++*count;
    }
    return true;
}

// A NULL replacement removes the vote. The target is locked before
// its author, as in ordinary Post deletion. All writes share one txn.
static status_t change_vote(bdb_server srv, dbid_t post_id,
    dbid_t user_id, Vote replacement)
{
    assert(srv != NULL);
    if (post_id <= 0 || user_id <= 0
    ||  (replacement != NULL && !valid_vote(replacement)))
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);

    DB *posts = bdb_server_get_db(srv, DB_SUB_POST);
    struct post_tag post;
    DBT pk = {0}, pd = {0};
    pk.data = &post_id;
    pk.size = sizeof post_id;
    pd.data = &post;
    pd.ulen = sizeof post;
    pd.flags = DB_DBT_USERMEM;
    int ret = posts->get(posts, txn, &pk, &pd, DB_RMW);
    if (ret != 0)
        return abort_post_vote(srv, txn, post_vote_db_errno(ret));
    if (pd.size != sizeof post || post.id != post_id || post.user_id <= 0)
        return abort_post_vote(srv, txn, EIO);

    DB *votes = bdb_server_get_db(srv, DB_POST_VOTE);
    struct relation_key pair = { post_id, user_id };
    struct vote_tag old = {0}, next = {0};
    DBT vk = {0}, vd = {0};
    vk.data = &pair;
    vk.size = sizeof pair;
    vd.data = &old;
    vd.ulen = sizeof old;
    vd.flags = DB_DBT_USERMEM;
    ret = votes->get(votes, txn, &vk, &vd, DB_RMW);
    bool exists = ret == 0;
    if (!exists && ret != DB_NOTFOUND)
        return abort_post_vote(srv, txn, post_vote_db_errno(ret));
    if (exists && (vd.size != sizeof old || !valid_vote(&old)))
        return abort_post_vote(srv, txn, EIO);
    if (!exists) {
        if (replacement == NULL)
            return abort_post_vote(srv, txn, ENOENT);
        old = (struct vote_tag){0};
    }
    if (replacement != NULL) {
        next = *replacement;
        if (exists)
            next.created = old.created;
    }

    DB *users = bdb_server_get_db(srv, DB_USER_USER);
    struct user_tag author;
    DBT uk = {0}, ud = {0};
    uk.data = &post.user_id;
    uk.size = sizeof post.user_id;
    ud.data = &author;
    ud.ulen = sizeof author;
    ud.flags = DB_DBT_USERMEM;
    ret = users->get(users, txn, &uk, &ud, DB_RMW);
    if (ret != 0)
        return abort_post_vote(srv, txn, post_vote_db_errno(ret));
    if (ud.size != sizeof author || author.id != post.user_id)
        return abort_post_vote(srv, txn, EIO);
    if (!exists && user_id != post.user_id) {
        DBT voter = {0};
        voter.data = &user_id;
        voter.size = sizeof user_id;
        ret = users->exists(users, txn, &voter, 0);
        if (ret != 0)
            return abort_post_vote(srv, txn, post_vote_db_errno(ret));
    }

    if (old.upvotes != next.upvotes || old.downvotes != next.downvotes) {
        if (!change_count(&post.upvotes, old.upvotes, next.upvotes)
        ||  !change_count(&post.downvotes, old.downvotes, next.downvotes)
        ||  !change_count(&author.post_upvotes, old.upvotes, next.upvotes)
        ||  !change_count(&author.post_downvotes, old.downvotes,
                next.downvotes))
            return abort_post_vote(srv, txn, EIO);
        if (replacement == NULL)
            ret = votes->del(votes, txn, &vk, 0);
        else {
            vd.data = &next;
            vd.size = sizeof next;
            ret = votes->put(votes, txn, &vk, &vd,
                exists ? 0 : DB_NOOVERWRITE);
        }
        if (ret != 0)
            return abort_post_vote(srv, txn, post_vote_db_errno(ret));
        ret = posts->put(posts, txn, &pk, &pd, 0);
        if (ret != 0)
            return abort_post_vote(srv, txn, post_vote_db_errno(ret));
        ret = users->put(users, txn, &uk, &ud, 0);
        if (ret != 0)
            return abort_post_vote(srv, txn, post_vote_db_errno(ret));
    }
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    errno = old_errno;
    return success;
}

status_t bdb_post_vote_set(bdb_server srv, dbid_t post_id,
    dbid_t user_id, Vote p)
{
    assert(srv != NULL);
    assert(p != NULL);
    return change_vote(srv, post_id, user_id, p);
}

status_t bdb_post_vote_delete(bdb_server srv, dbid_t post_id,
    dbid_t user_id)
{
    assert(srv != NULL);
    return change_vote(srv, post_id, user_id, NULL);
}

status_t bdb_post_vote_get(bdb_server srv, dbid_t post_id,
    dbid_t user_id, Vote p)
{
    assert(srv != NULL);
    assert(p != NULL);
    if (post_id <= 0 || user_id <= 0)
        return fail(EINVAL);
    int old_errno = errno;
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    struct relation_key pair = { post_id, user_id };
    struct vote_tag record;
    DBT key = {0}, data = {0};
    key.data = &pair;
    key.size = sizeof pair;
    data.data = &record;
    data.ulen = sizeof record;
    data.flags = DB_DBT_USERMEM;
    DB *db = bdb_server_get_db(srv, DB_POST_VOTE);
    int ret = db->get(db, txn, &key, &data, 0);
    if (ret != 0)
        return abort_post_vote(srv, txn, post_vote_db_errno(ret));
    if (data.size != sizeof record || !valid_vote(&record))
        return abort_post_vote(srv, txn, EIO);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    *p = record;
    errno = old_errno;
    return success;
}

status_t bdb_post_vote_list(bdb_server srv, bool by_post, dbid_t id,
    dbid_t after, struct vote_entry *entries, uint32_t limit,
    uint32_t *count)
{
    assert(srv != NULL);
    assert(entries != NULL);
    assert(count != NULL);
    if (id <= 0 || after < 0 || limit == 0 || limit > BEEP_VOTE_PAGE_MAX)
        return fail(EINVAL);
    int old_errno = errno;
    DB *db = bdb_server_get_db(srv,
        by_post ? DB_POST_VOTE_POST : DB_POST_VOTE_USER);
    DB_TXN *txn = bdb_server_begin(srv);
    if (txn == NULL)
        return fail(EIO);
    DBC *cursor;
    int ret = db->cursor(db, txn, &cursor, 0);
    if (ret != 0)
        return abort_post_vote(srv, txn, post_vote_db_errno(ret));
    struct relation_key pair = by_post
        ? (struct relation_key){ id, after }
        : (struct relation_key){ after, id };
    dbid_t index_key = id;
    struct vote_tag record;
    struct vote_entry page[BEEP_VOTE_PAGE_MAX] = {0};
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
    data.ulen = sizeof record;
    data.flags = DB_DBT_USERMEM;
    uint32_t op = after == 0 ? DB_SET : DB_GET_BOTH_RANGE;
    uint32_t n = 0;
    int cause = 0;
    while (n < limit) {
        ret = cursor->pget(cursor, &key, &primary, &data, op);
        if (ret == DB_NOTFOUND)
            break;
        if (ret != 0) {
            cause = post_vote_db_errno(ret);
            break;
        }
        if (key.size != sizeof index_key || index_key != id
        ||  primary.size != sizeof pair || data.size != sizeof record
        ||  pair.object_id <= 0 || pair.user_id <= 0 || !valid_vote(&record)
        ||  (by_post ? pair.object_id : pair.user_id) != id) {
            cause = EIO;
            break;
        }
        op = DB_NEXT_DUP;
        if ((by_post ? pair.user_id : pair.object_id) == after)
            continue;
        page[n++] = (struct vote_entry){ pair.object_id, pair.user_id,
            record.created, record.upvotes, record.downvotes };
    }
    ret = cursor->close(cursor);
    if (ret != 0 && cause == 0)
        cause = post_vote_db_errno(ret);
    if (cause != 0)
        return abort_post_vote(srv, txn, cause);
    if (!bdb_server_commit(srv, txn))
        return fail(EIO);
    memcpy(entries, page, n * sizeof *entries);
    *count = n;
    errno = old_errno;
    return success;
}
