#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <stdatomic.h>
#include <db.h>

#include <meta_common.h>

#include <bdb_server.h>
#include <db_user.h>
#include <beep_db.h>

struct bdb_server_tag {
    DB_ENV *envp; 
    const char *homedir;
    pthread_t checkpoint_tid;
    _Atomic bool shutting_down;

    // Some stats
    _Atomic size_t ncommits, ncommit_failures;
    _Atomic size_t nrollbacks, nrollback_failures;
};

// Lots of databases. One primary, dbp, three secondary ones for unique constraints,
// and finally a place for the user sequence to be stored.
// 20251202: We need a unified way of dealing with databases, as there will be lots of them.
// So we're back to the good old database struct and will add functions do deal with them.
// 20251204: Since we must open all or nothing when starting, we merge all db_create/open/
// db_sequence_create, accociate. So no longer per database, now we go per *server*.
struct database {
    int id;
    DB *dbp; 
    void *txp;                   // Transaction pointer
    const char *diskfile; 
    const char *logical_db_name; // Optional
    int access;     // BTREE/QUEUE/HASH
    uint32_t set_flags;
    uint32_t open_flags;
    int mode; // File's mode on disk (think umask)
};

#define DEFAULT_SET_FLAGS  (0)
#define DEFAULT_OPEN_FLAGS (DB_AUTO_COMMIT | DB_CREATE | DB_THREAD)
#define DEFAULT_MODE_FLAGS (0600)

static struct database databases[] = {
    // user
    { DB_USER_USER,     NULL, NULL, "users.db",          NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_USER_NAME,     NULL, NULL, "users_name.db",     NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_USER_NICK,     NULL, NULL, "users_nick.db",     NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_USER_EMAIL,    NULL, NULL, "users_email.db",    NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_USER_SEQUENCE, NULL, NULL, "users_sequence.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },

    // sub(reddits)
    { DB_SUB_SUB,           NULL, NULL, "subs.db",           NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_MODERATORS,    NULL, NULL, "sub_moderators.db", NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_RULES,         NULL, NULL, "sub_rules.db",      NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_BLOCKED_USERS, NULL, NULL, "blocked_users.db",  NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_SUBSCRIBERS,   NULL, NULL, "subscribers.db",    NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_POST,          NULL, NULL, "sub_posts.db",      NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_POST_COMMENT,  NULL, NULL, "sub_comments.db",   NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_SEQUENCE,      NULL, NULL, "subs_sequence.db",  NULL, DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },

    // Secondary indexes and additional primary databases.
    { DB_SUB_NAME,             NULL, NULL, "subs_name.db", NULL,
        DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUB_CREATOR,          NULL, NULL, "subs_creator.db", NULL,
        DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_SUB,             NULL, NULL, "posts_sub.db", NULL,
        DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_USER,            NULL, NULL, "posts_user.db", NULL,
        DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_POST,         NULL, NULL, "comments_post.db", NULL,
        DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_USER,         NULL, NULL, "comments_user.db", NULL,
        DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_PARENT,       NULL, NULL, "comments_parent.db", NULL,
        DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_RULE_SUB,             NULL, NULL, "rules_sub.db", NULL,
        DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_MODERATOR_USER,       NULL, NULL, "moderators_user.db", NULL,
        DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_SUBSCRIBER_USER,      NULL, NULL, "subscribers_user.db", NULL,
        DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_BLOCKED_USER,         NULL, NULL, "blocked_users_user.db", NULL,
        DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_VOTE,            NULL, NULL, "post_votes.db", NULL,
        DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_VOTE_USER,       NULL, NULL, "post_votes_user.db", NULL,
        DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_VOTE,         NULL, NULL, "comment_votes.db", NULL,
        DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_VOTE_USER,    NULL, NULL, "comment_votes_user.db", NULL,
        DB_BTREE, DB_DUPSORT, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_POST_SEQUENCE,        NULL, NULL, "posts_sequence.db", NULL,
        DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_COMMENT_SEQUENCE,     NULL, NULL, "comments_sequence.db", NULL,
        DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
    { DB_RULE_SEQUENCE,        NULL, NULL, "rules_sequence.db", NULL,
        DB_BTREE, DEFAULT_SET_FLAGS, DEFAULT_OPEN_FLAGS, DEFAULT_MODE_FLAGS },
};

static struct sequence {
    int dbid, seqid;
    DB_SEQUENCE *seq;
    DBT key;
    char name[50];
    db_seq_t initial_value;
} sequences[] = {
    { DB_USER_USER, DB_USER_SEQUENCE, NULL, {0, }, "user_sequence", 1},
    { DB_SUB_SUB,   DB_SUB_SEQUENCE,  NULL, {0, }, "subs_sequence", 1},
    { DB_SUB_POST, DB_POST_SEQUENCE, NULL, {0, }, "post_sequence", 1},
    { DB_SUB_POST_COMMENT, DB_COMMENT_SEQUENCE, NULL, {0, },
        "comment_sequence", 1},
    { DB_SUB_RULES, DB_RULE_SEQUENCE, NULL, {0, }, "rule_sequence", 1},
};

static status_t close_databases(void)
{
    // Close databases in reverse order, iow primary db last.
    size_t n = sizeof databases / sizeof *databases;
    while (n) {
        struct database *db = &databases[--n]; 
        db->dbp->close(db->dbp, 0);
        db->dbp = NULL;
    }

    return success;
}

DB *bdb_server_get_db(bdb_server p, int id)
{
    (void)p;
    assert(id >= 0);
    assert((size_t)id < sizeof databases / sizeof *databases);

    return databases[id].dbp;
}

DB_SEQUENCE* bdb_server_get_sequence(bdb_server p, int id)
{
    (void)p;
    assert(id >= 0);

    size_t i, n = sizeof sequences / sizeof *sequences;
    for (i = 0; i < n; i++) {
        if (sequences[i].seqid == id)
            return sequences[i].seq;
    }

    return NULL;
}

// Checkpoint from time to time.
// Code's from the Core-C-Txn.pdf and needs more love eventually.
// meta_process FTW
static void *checkpoint_thread(void *varg)
{
    bdb_server srv = varg;

    while (!srv->shutting_down) {
        int ret = srv->envp->txn_checkpoint(srv->envp, 0, 0, 0);
        if (ret != 0) {
            srv->envp->err(srv->envp, ret, "checkpoint thread");
            exit(1);
        }

        sleep(5);
    }

    return NULL;
}

// Now sequences. They're a bit silly as they're databases, but 'special' ones.
// They're created with db_create() and are open() already, but we need
// some extra magic words
// The database is more like a backing store for the sequences.
// We have a separate table for the actual sequence of type DB_SEQUENCE.
static status_t create_sequences(void)
{
    struct sequence *seq = sequences;
    size_t i, n = sizeof sequences / sizeof *sequences;
    for (i = 0; i < n; i++) {
        memset(&seq[i].key, 0, sizeof seq[i].key);
        seq[i].key.data = seq[i].name;
        seq[i].key.size = (uint32_t)strlen(seq[i].name) + 1;
        int ret = db_sequence_create(&seq[i].seq, databases[seq[i].seqid].dbp, 0);
        if (ret != 0)
            goto init_err;

        ret = seq[i].seq->initial_value(seq[i].seq, seq[i].initial_value);
        if (ret != 0)
            goto init_err;
        
    }



    return success;

init_err:
    while(i-- > 0)  {
        seq[i].seq->close(seq[i].seq, 0);
        seq[i].seq = NULL;
    }

    return failure;

}

static status_t open_sequences(void)
{
    size_t i, n = sizeof sequences / sizeof *sequences;
    struct sequence *seq = sequences;
    uint32_t open_flags = DB_CREATE | DB_AUTO_COMMIT;

    for (i = 0; i < n; i++) {
        int ret = seq[i].seq->open(seq[i].seq, NULL, &seq[i].key, open_flags);
        if (ret != 0) {
            while(i--)
                seq[i].seq->close(seq[i].seq, 0);

            return failure;
        }
    }

    return success;
}

static status_t close_sequences(void)
{
    size_t i, n = sizeof sequences / sizeof *sequences;
    for (i = 0; i < n; i++) 
        sequences[i].seq->close(sequences[i].seq, 0);

    return success;
}

static status_t create_databases(bdb_server p)
{
    assert(p != NULL);

    size_t i, n = sizeof databases / sizeof *databases;
    for (i = 0; i < n; i++) {
        int ret = db_create(&databases[i].dbp, p->envp, 0);
        if (ret != 0) {
            while (i-- > 0) {
                struct database *db = &databases[i]; 
                db->dbp->close(db->dbp, 0);
                db->dbp = NULL;
            }

            return failure;
        }
    }

    return success;
}

// Apply database flags after creation and before opening any database.
static status_t configure_databases(void)
{
    size_t n = sizeof databases / sizeof *databases;
    for (size_t i = 0; i < n; i++) {
        struct database *db = &databases[i];
        if (db->set_flags != 0
        &&  db->dbp->set_flags(db->dbp, db->set_flags) != 0)
            return failure;
    }

    return success;
}

// Secondary keys borrow bytes from the primary key or record. DBT data
// need not be suitably aligned for a C struct pointer.
static int field_key(const DBT *src, size_t offset, size_t size, DBT *dst)
{
    if (offset > src->size || size > src->size - offset)
        return EINVAL;

    memset(dst, 0, sizeof *dst);
    dst->data = (char *)src->data + offset;
    dst->size = (uint32_t)size;
    return 0;
}

static int get_sub_name(DB *db, const DBT *key, const DBT *data, DBT *out)
{
    (void)db;
    (void)key;
    int ret = field_key(data, offsetof(struct sub_tag, name),
        sizeof(name_t), out);
    if (ret != 0)
        return ret;

    const char *end = memchr(out->data, '\0', out->size);
    if (end == NULL)
        return EINVAL;

    out->size = (uint32_t)(end - (const char *)out->data) + 1;
    return 0;
}

// Generate the identical fixed-width secondary-key callbacks.
#define INDEX_FIELD(fn, type, field, source, unused) \
static int fn(DB *db, const DBT *key, const DBT *data, DBT *out) \
{ \
    (void)db; \
    (void)unused; \
    return field_key(source, offsetof(struct type, field), \
        sizeof(((struct type *)0)->field), out); \
}

INDEX_FIELD(get_sub_creator, sub_tag, creator_id, data, key)
INDEX_FIELD(get_post_sub, post_tag, sub_id, data, key)
INDEX_FIELD(get_post_user, post_tag, user_id, data, key)
INDEX_FIELD(get_comment_post, comment_tag, post_id, data, key)
INDEX_FIELD(get_comment_user, comment_tag, user_id, data, key)
INDEX_FIELD(get_rule_sub, rule_tag, sub_id, data, key)
INDEX_FIELD(get_relation_user, relation_key, user_id, key, data)

#undef INDEX_FIELD

static int get_comment_parent(DB *db, const DBT *key, const DBT *data,
    DBT *out)
{
    (void)db;
    (void)key;
    dbid_t parent;
    int ret = field_key(data, offsetof(struct comment_tag, parent_id),
        sizeof parent, out);
    if (ret != 0)
        return ret;

    memcpy(&parent, out->data, sizeof parent);
    // Root comments have no parent; find them via the post index.
    return parent == 0 ? DB_DONOTINDEX : 0;
}

const struct association {
    int primary;
    int secondary;
    int (*callback)(DB *, const DBT *, const DBT *, DBT *);
    uint32_t flags;
} associations[] = {
    { DB_USER_USER, DB_USER_NAME,  get_user_name,  DB_AUTO_COMMIT },
    { DB_USER_USER, DB_USER_NICK,  get_user_nick,  DB_AUTO_COMMIT },
    { DB_USER_USER, DB_USER_EMAIL, get_user_email, DB_AUTO_COMMIT },

    // Populate new secondary indexes when they are first associated.
    { DB_SUB_SUB, DB_SUB_NAME,
        get_sub_name, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_SUB, DB_SUB_CREATOR,
        get_sub_creator, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_POST, DB_POST_SUB,
        get_post_sub, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_POST, DB_POST_USER,
        get_post_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_POST_COMMENT, DB_COMMENT_POST,
        get_comment_post, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_POST_COMMENT, DB_COMMENT_USER,
        get_comment_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_POST_COMMENT, DB_COMMENT_PARENT,
        get_comment_parent, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_RULES, DB_RULE_SUB,
        get_rule_sub, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_MODERATORS, DB_MODERATOR_USER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_SUBSCRIBERS, DB_SUBSCRIBER_USER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_SUB_BLOCKED_USERS, DB_BLOCKED_USER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_POST_VOTE, DB_POST_VOTE_USER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },
    { DB_COMMENT_VOTE, DB_COMMENT_VOTE_USER,
        get_relation_user, DB_AUTO_COMMIT | DB_CREATE },
};


// Associate primary db with secondary ones. 
static status_t associate_databases(void)
{
    size_t n = sizeof associations / sizeof *associations;

    for (size_t i = 0; i < n; i++) {
        const struct association *a = &associations[i];

        DB *primary = databases[a->primary].dbp;
        DB *secondary = databases[a->secondary].dbp;

        int ret = primary->associate(primary, NULL, secondary, a->callback, a->flags);

        if (ret != 0)
            return failure;
    }

    return success;
}

// create and open the databases, sequences and associations
static status_t open_databases(void)
{
    struct database *db = databases;
    
    size_t i, n = sizeof databases / sizeof *databases;
    for (i = 0; i < n; i++) {
        int ret = db[i].dbp->open(db[i].dbp, NULL, db[i].diskfile,
            db[i].logical_db_name, db[i].access, db[i].open_flags,
            db[i].mode);

        if (ret != 0) {
            while (i-- > 0)
                databases[i].dbp->close(databases[i].dbp, 0);
            
            return failure;
        }
    }

    status_t ret =  associate_databases();
    if (ret == failure)
        close_databases();
    return ret;
}

// Set up the environment
static const uint32_t env_flags 
    = DB_CREATE 
    | DB_INIT_LOCK 
    | DB_INIT_LOG 
    | DB_INIT_MPOOL 
    | DB_THREAD 
    | DB_INIT_TXN;

static status_t open_environment(bdb_server p)
{
    assert(p != NULL);
    DB_ENV *envp = NULL;
    p->checkpoint_tid = 0;

    int ret = db_env_create(&envp, 0);
    if (ret != 0)
        return failure;

    ret = envp->set_flags(envp, DB_TXN_WRITE_NOSYNC, 1);
    if (ret != 0)
        goto err;

    ret = envp->open(envp, p->homedir, env_flags, 0);
    if (ret != 0)
        goto err;

    p->envp = envp;
    return success;

err:
    envp->close(envp, 0);
    return failure;
}

static void close_environment(bdb_server p)
{
    assert(p != NULL);
    p->envp->close(p->envp, 0);
    p->envp = NULL;
}

status_t bdb_server_do_func(void *v)
{
    // We need a DB Environment since we want transactions et.al.
    bdb_server p = v;
    assert(p != NULL);

    if (!open_environment(p))
        return failure;

    if (!create_databases(p))
        goto err_create_db;

    if (!configure_databases()) {
        close_databases();
        goto err_open_db;
    }

    // Open all databases
    status_t rc = open_databases();
    if (rc == failure)
        goto err_open_db;

    if (!create_sequences()) 
        goto err_create_sequences;

    if (!open_sequences())
        goto err_open_sequences;

    // Now we seem to need to deal with checkpoint ourselves.
    int ret = pthread_create(&p->checkpoint_tid, NULL, checkpoint_thread, p);
    if (ret != 0)
        goto err_thread;

    return success;

err_thread:
    close_sequences();

err_create_sequences:
err_open_sequences:
    close_databases();

err_open_db:
err_create_db:
    p->envp->close(p->envp, 0);
    p->envp = NULL;
    return failure;
}

// If do_func() failed, we need to reverse whatever do_func() did
// So kill checkpoint thread, close all databases, close env. 
status_t bdb_server_undo_func(void *v)
{
    bdb_server p = v;

    // Stop the checkpoint thread
    p->shutting_down = true;
    pthread_join(p->checkpoint_tid, NULL);

    close_sequences();
    close_databases();

    // Close the environment too
    int ret = p->envp->close(p->envp, 0);
    if (ret != 0)
        fprintf(stderr, "env close failed: %s\n", db_strerror(ret));

    return ret == 0 ? success : failure;
}

status_t bdb_server_run_func(void *v)
{
    bdb_server p = v;
    (void)p;
    return success;
}

status_t bdb_server_shutdown_func(void *v)
{
    bdb_server p = v;
    p->shutting_down = true;
    pthread_join(p->checkpoint_tid, NULL);

    // clean up, as in close stuff
    close_sequences();
    close_databases();

    // Close the environment too
    close_environment(p);
    return success;
}

                 
bdb_server bdb_server_new(void)
{
    bdb_server new = calloc(1, sizeof *new);
    if (new == NULL)
        return NULL;

    new->envp = NULL;
    new->homedir = ".";
    new->checkpoint_tid = 0;
    new->shutting_down = false;
    new->envp = NULL;

    atomic_init(&new->shutting_down, 0);
    atomic_init(&new->ncommits, 0);
    atomic_init(&new->ncommit_failures, 0);
    atomic_init(&new->nrollbacks, 0);
    atomic_init(&new->nrollback_failures, 0);

    return new;
}

void bdb_server_free(bdb_server this)
{
    if (this != NULL) {
        // Semantics: Do we want the dtor to close everything? Not really
        free(this);
    }
}


DB_TXN* bdb_server_begin(bdb_server p)
{
    assert(p != NULL);
    DB_TXN *txn = NULL;
    int ret = p->envp->txn_begin(p->envp, NULL, &txn, 0);
    if (ret != 0)
        return NULL;

    return txn;
}

status_t bdb_server_commit(bdb_server p, DB_TXN *txn)
{
    assert(p != NULL);
    assert(txn != NULL);

    int ret = txn->commit(txn, 0);
    if (ret == 0) {
        p->ncommits++;
        return success;
    }

    p->ncommit_failures++;
    return failure;
}


status_t bdb_server_rollback(bdb_server p, DB_TXN *txn)
{
    assert(p != NULL);
    assert(txn != NULL);

    int ret = txn->abort(txn);
    if (ret == 0) {
        p->nrollbacks++;
        return success;
    }

    p->nrollback_failures++;
    return failure;
}

