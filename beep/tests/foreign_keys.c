// Exercise BDB constraints directly, without the client validation.
// Run only in a fresh, disposable database directory.
#include <assert.h>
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

int main(void)
{
    bdb_server srv = bdb_server_new();
    CHECK(srv != NULL);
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

    CHECK(bdb_server_shutdown_func(srv));
    bdb_server_free(srv);
    puts("foreign keys: OK");
    return EXIT_SUCCESS;
}
