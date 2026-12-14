// Exercise BDB constraints directly, without the client validation.
// Run only in a fresh, disposable database directory.
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <db.h>

#include <bdb_server.h>
#include <beep_db.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

#define CHECK_DB(expr, expected) do { \
    int actual_rc = (expr); \
    int expected_rc = (expected); \
    if (actual_rc != expected_rc) { \
        fprintf(stderr, "%s:%d: %s: got %d (%s), expected %d (%s)\n", \
            __FILE__, __LINE__, #expr, actual_rc, db_strerror(actual_rc), \
            expected_rc, db_strerror(expected_rc)); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static int put(bdb_server srv, int id, void *key, size_t keysize,
    void *record, size_t recordsize)
{
    assert(srv != NULL);
    assert(id >= 0);
    assert(key != NULL);
    assert(keysize > 0 && keysize <= UINT32_MAX);
    assert(record != NULL);
    assert(recordsize > 0 && recordsize <= UINT32_MAX);
    DB *db = bdb_server_get_db(srv, id);
    DB_TXN *txn = bdb_server_begin(srv);
    CHECK(txn != NULL);
    DBT k = { .data = key, .size = (uint32_t)keysize };
    DBT v = { .data = record, .size = (uint32_t)recordsize };
    int rc = db->put(db, txn, &k, &v, DB_NOOVERWRITE);
    if (rc == 0)
        CHECK(bdb_server_commit(srv, txn));
    else
        CHECK(bdb_server_rollback(srv, txn));
    return rc;
}

static int del(bdb_server srv, int id, dbid_t key)
{
    assert(srv != NULL);
    assert(id >= 0);
    assert(key > 0);
    DB *db = bdb_server_get_db(srv, id);
    DB_TXN *txn = bdb_server_begin(srv);
    CHECK(txn != NULL);
    DBT k = { .data = &key, .size = sizeof key };
    int rc = db->del(db, txn, &k, 0);
    if (rc == 0)
        CHECK(bdb_server_commit(srv, txn));
    else
        CHECK(bdb_server_rollback(srv, txn));
    return rc;
}

static int exists(bdb_server srv, int id, void *key, size_t keysize)
{
    assert(srv != NULL);
    assert(id >= 0);
    assert(key != NULL);
    assert(keysize > 0 && keysize <= UINT32_MAX);
    DB *db = bdb_server_get_db(srv, id);
    DB_TXN *txn = bdb_server_begin(srv);
    CHECK(txn != NULL);
    DBT k = { .data = key, .size = (uint32_t)keysize };
    int rc = db->exists(db, txn, &k, 0);
    CHECK(bdb_server_commit(srv, txn));
    return rc;
}

#define PUT(srv, db, rec) put(srv, db, &(rec).id, sizeof (rec).id, \
    &(rec), sizeof (rec))

// Use independent files so the first writes cannot contend on a page.
// Both transactions hold a write lock before either requests the other.
struct deadlock_writer {
    bdb_server srv;
    DB *first;
    DB *second;
    pthread_barrier_t *barrier;
    uint32_t value;
    int result;
};

static int deadlock_put(DB *db, DB_TXN *txn, uint32_t id, uint32_t val)
{
    assert(db != NULL);
    assert(txn != NULL);
    DBT key = { .data = &id, .size = sizeof id };
    DBT data = { .data = &val, .size = sizeof val };
    return db->put(db, txn, &key, &data, 0);
}

static void *deadlock_writer(void *arg)
{
    assert(arg != NULL);
    struct deadlock_writer *w = arg;
    DB_TXN *txn = bdb_server_begin(w->srv);
    CHECK(txn != NULL);
    CHECK_DB(deadlock_put(w->first, txn, 1, w->value), 0);
    // Only the owner of this file writes its marker (key 2).
    CHECK_DB(deadlock_put(w->first, txn, 2, w->value), 0);
    int ret = pthread_barrier_wait(w->barrier);
    CHECK(ret == 0 || ret == PTHREAD_BARRIER_SERIAL_THREAD);
    w->result = deadlock_put(w->second, txn, 1, w->value);
    if (w->result == DB_LOCK_DEADLOCK)
        CHECK(bdb_server_rollback(w->srv, txn));
    else {
        CHECK_DB(w->result, 0);
        CHECK(bdb_server_commit(w->srv, txn));
    }
    return NULL;
}

static void check_deadlock_value(DB *db, DB_TXN *txn, uint32_t id,
    int expected, uint32_t value)
{
    assert(db != NULL);
    assert(txn != NULL);
    uint32_t actual = 0;
    DBT key = { .data = &id, .size = sizeof id };
    DBT data = { .data = &actual, .ulen = sizeof actual,
        .flags = DB_DBT_USERMEM };
    CHECK_DB(db->get(db, txn, &key, &data, 0), expected);
    if (expected == 0) {
        CHECK(data.size == sizeof actual);
        CHECK(actual == value);
    }
}

static void check_deadlock(bdb_server srv)
{
    assert(srv != NULL);
    DB *user = bdb_server_get_db(srv, DB_USER_USER);
    DB_ENV *env = user->get_env(user);
    CHECK(env != NULL);
    DB *a, *b;
    CHECK_DB(db_create(&a, env, 0), 0);
    CHECK_DB(db_create(&b, env, 0), 0);
    uint32_t flags = DB_CREATE | DB_AUTO_COMMIT | DB_THREAD;
    CHECK_DB(a->open(a, NULL, "deadlock_a.db", NULL, DB_BTREE,
        flags, 0600), 0);
    CHECK_DB(b->open(b, NULL, "deadlock_b.db", NULL, DB_BTREE,
        flags, 0600), 0);

    DB_TXN *txn = bdb_server_begin(srv);
    CHECK(txn != NULL);
    CHECK_DB(deadlock_put(a, txn, 1, 0), 0);
    CHECK_DB(deadlock_put(b, txn, 1, 0), 0);
    CHECK(bdb_server_commit(srv, txn));

    pthread_barrier_t barrier;
    CHECK(pthread_barrier_init(&barrier, NULL, 2) == 0);
    struct deadlock_writer x = { srv, a, b, &barrier, 1, -1 };
    struct deadlock_writer y = { srv, b, a, &barrier, 2, -1 };
    pthread_t xtid, ytid;
    CHECK(pthread_create(&xtid, NULL, deadlock_writer, &x) == 0);
    CHECK(pthread_create(&ytid, NULL, deadlock_writer, &y) == 0);
    CHECK(pthread_join(xtid, NULL) == 0);
    CHECK(pthread_join(ytid, NULL) == 0);
    CHECK(pthread_barrier_destroy(&barrier) == 0);
    CHECK((x.result == 0 && y.result == DB_LOCK_DEADLOCK)
        || (y.result == 0 && x.result == DB_LOCK_DEADLOCK));

    // Both common keys belong to the winner. The loser's marker
    // must be absent, proving that its earlier write was rolled back.
    uint32_t winner = x.result == 0 ? x.value : y.value;
    txn = bdb_server_begin(srv);
    CHECK(txn != NULL);
    check_deadlock_value(a, txn, 1, 0, winner);
    check_deadlock_value(b, txn, 1, 0, winner);
    check_deadlock_value(a, txn, 2,
        x.result == 0 ? 0 : DB_NOTFOUND, x.value);
    check_deadlock_value(b, txn, 2,
        y.result == 0 ? 0 : DB_NOTFOUND, y.value);
    CHECK(bdb_server_commit(srv, txn));
    CHECK_DB(a->close(a, 0), 0);
    CHECK_DB(b->close(b, 0), 0);
    puts("deadlock detection: OK");
}

static void *shutdown_worker(void *arg)
{
    assert(arg != NULL);
    CHECK(bdb_server_shutdown_func(arg));
    return NULL;
}

static void check_request_shutdown(bdb_server srv, dbid_t user_id)
{
    assert(srv != NULL);
    assert(user_id > 0);

    // Hold two admissions while another thread starts shutdown.
    CHECK(bdb_server_begin_request(srv));
    CHECK(bdb_server_begin_request(srv));
    pthread_t tid;
    CHECK(pthread_create(&tid, NULL, shutdown_worker, srv) == 0);

    // Observe the gate closing, rather than relying on a sleep.
    // The test runner bounds the wait if the gate never closes.
    while (bdb_server_begin_request(srv)) {
        bdb_server_end_request(srv);
        sched_yield();
    }
    CHECK(errno == ESHUTDOWN);

    // Storage must remain usable by requests already admitted.
    CHECK_DB(exists(srv, DB_USER_USER, &user_id, sizeof user_id), 0);
    CHECK(!bdb_server_end_request(srv));
    CHECK(!bdb_server_begin_request(srv));
    CHECK(errno == ESHUTDOWN);
    CHECK_DB(exists(srv, DB_USER_USER, &user_id, sizeof user_id), 0);
    CHECK(!bdb_server_end_request(srv));
    CHECK(pthread_join(tid, NULL) == 0);

    // The gate is still alive and closed after storage teardown.
    CHECK(!bdb_server_begin_request(srv));
    CHECK(errno == ESHUTDOWN);
    puts("request shutdown: OK");
}

int main(void)
{
    bdb_server srv = bdb_server_new();
    CHECK(srv != NULL);
    CHECK(!bdb_server_begin_request(srv));
    CHECK(errno == ESHUTDOWN);
    CHECK(bdb_server_do_func(srv));

    // Self-referencing user index: zero means no recommender.
    struct user_tag u1 = { .id = 1, .name = "one", .nick = "n1",
        .email = "one@example.invalid" };
    struct user_tag u2 = { .id = 2, .recommended_by_user = 1,
        .name = "two", .nick = "n2", .email = "two@example.invalid" };
    CHECK_DB(PUT(srv, DB_USER_USER, u2), DB_FOREIGN_CONFLICT);
    CHECK_DB(PUT(srv, DB_USER_USER, u1), 0);
    CHECK_DB(PUT(srv, DB_USER_USER, u2), 0);
    CHECK_DB(del(srv, DB_USER_USER, u1.id), DB_FOREIGN_CONFLICT);

    struct sub_tag sub = { .id = 1, .creator_id = u1.id,
        .name = "test" };
    CHECK_DB(PUT(srv, DB_SUB_SUB, sub), 0);
    struct post_tag post = { .id = 1, .user_id = u1.id, .sub_id = 99 };
    CHECK_DB(PUT(srv, DB_SUB_POST, post), DB_FOREIGN_CONFLICT);
    post.sub_id = sub.id;
    CHECK_DB(PUT(srv, DB_SUB_POST, post), 0);

    struct comment_tag comment = { .id = 1, .post_id = post.id,
        .user_id = u1.id, .parent_id = 99 };
    CHECK_DB(PUT(srv, DB_SUB_POST_COMMENT, comment), DB_FOREIGN_CONFLICT);
    comment.parent_id = 0;
    CHECK_DB(PUT(srv, DB_SUB_POST_COMMENT, comment), 0);
    CHECK_DB(del(srv, DB_SUB_POST, post.id), DB_FOREIGN_CONFLICT);
    CHECK_DB(del(srv, DB_SUB_POST_COMMENT, comment.id), 0);

    // CASCADE for a saved-post relationship, with no counter updates.
    struct relation_key key = { .object_id = post.id, .user_id = u2.id };
    struct saved_post_tag saved = {0};
    CHECK_DB(put(srv, DB_SAVED_POST, &key, sizeof key,
        &saved, sizeof saved), 0);
    CHECK_DB(del(srv, DB_USER_USER, u2.id), 0);
    CHECK_DB(exists(srv, DB_SAVED_POST, &key, sizeof key), DB_NOTFOUND);

    // A tag association cannot be cascaded: Tag.posts must be updated.
    struct tag_tag tag = { .id = 1, .name = "test" };
    CHECK_DB(PUT(srv, DB_TAG, tag), 0);
    struct post_tag_key ptkey = { .post_id = post.id, .tag_id = tag.id };
    struct post_tag_tag pt = {0};
    CHECK_DB(put(srv, DB_POST_TAG, &ptkey, sizeof ptkey,
        &pt, sizeof pt), 0);
    CHECK_DB(del(srv, DB_TAG, tag.id), DB_FOREIGN_CONFLICT);
    CHECK_DB(del(srv, DB_SUB_POST, post.id), DB_FOREIGN_CONFLICT);
    CHECK_DB(exists(srv, DB_POST_TAG, &ptkey, sizeof ptkey), 0);
    CHECK_DB(exists(srv, DB_SUB_POST, &post.id, sizeof post.id), 0);

    // A rejected delete must preserve any associated leaf records.
    key.user_id = u1.id;
    CHECK_DB(put(srv, DB_SAVED_POST, &key, sizeof key,
        &saved, sizeof saved), 0);
    CHECK_DB(del(srv, DB_SUB_POST, post.id), DB_FOREIGN_CONFLICT);
    CHECK_DB(exists(srv, DB_SAVED_POST, &key, sizeof key), 0);

    // Shared blobs must survive until upload references are removed.
    struct media_blob_tag blob = { .id = 1,
        .sha256 = "e3b0c44298fc1c149afbf4c8996fb924"
                  "27ae41e4649b934ca495991b7852b855" };
    CHECK_DB(PUT(srv, DB_MEDIA_BLOB, blob), 0);
    struct media_tag media = { .id = 1, .content_id = blob.id,
        .user_id = u1.id };
    CHECK_DB(PUT(srv, DB_MEDIA, media), 0);
    CHECK_DB(del(srv, DB_MEDIA_BLOB, blob.id), DB_FOREIGN_CONFLICT);
    CHECK_DB(del(srv, DB_MEDIA, media.id), 0);
    CHECK_DB(del(srv, DB_MEDIA_BLOB, blob.id), 0);

    check_deadlock(srv);
    check_request_shutdown(srv, u1.id);
    bdb_server_free(srv);
    puts("foreign keys: OK");
    return EXIT_SUCCESS;
}
