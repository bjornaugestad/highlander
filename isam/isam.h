#ifndef ISAM_H
#define ISAM_H

/* Draft public API. Contracts and numeric limits remain under review. */

#include <stdint.h>
#include <stddef.h>
#include <meta_common.h>

/* Opaque abstract data types. Their representations are private. */
struct isam_db;
struct isam_txn;
struct isam_cursor;
struct isam_schema;
struct isam_index_def;

#define ISAM_TXN_READ           UINT32_C(1)
#define ISAM_TXN_WRITE          UINT32_C(2)

#define ISAM_CURSOR_ASCENDING   UINT32_C(1)
#define ISAM_CURSOR_DESCENDING  UINT32_C(2)

#define ISAM_KEY_BYTES          UINT32_C(1)
#define ISAM_KEY_UINT           UINT32_C(2)
#define ISAM_KEY_SINT           UINT32_C(3)

#define ISAM_INDEX_UNIQUE       UINT32_C(1)
#define ISAM_INDEX_DUPLICATES   UINT32_C(2)

/*
 * Every function returns success or failure (status_t).
 * Failure returns set errno through fail(cause). Success does not promise
 * to clear errno.
 */

/* Schema and index definitions are owned by the schema object. */
status_t isam_schema_create(struct isam_schema **out_schema);
status_t isam_schema_destroy(struct isam_schema *schema);

status_t isam_schema_set_record_lengths(
    struct isam_schema *schema,
    size_t min_len,
    size_t max_len);

status_t isam_schema_add_index(
    struct isam_schema *schema,
    uint32_t flags,
    uint32_t *out_index_id,
    struct isam_index_def **out_index);

status_t isam_index_def_add_part(
    struct isam_index_def *index,
    uint64_t record_offset,
    size_t len,
    uint32_t type);

/* Database creation consumes the schema description but does not own it. */
status_t isam_create(
    const char *path,
    const struct isam_schema *schema);

status_t isam_open(
    const char *path,
    struct isam_db **out_db);
status_t isam_close(struct isam_db *db);

/* Commit and rollback finish the transaction and release its handle. */
status_t isam_tx_begin(
    struct isam_db *db,
    uint32_t mode,
    struct isam_txn **out_txn);

status_t isam_tx_commit(struct isam_txn *txn);
status_t isam_tx_rollback(struct isam_txn *txn);

status_t isam_record_insert(
    struct isam_txn *txn,
    const void *src,
    size_t srclen,
    uint64_t *out_record_id);

status_t isam_record_get(
    struct isam_txn *txn,
    uint64_t record_id,
    void *dest,
    size_t destsize,
    size_t *out_record_len);

status_t isam_record_update(
    struct isam_txn *txn,
    uint64_t record_id,
    const void *src,
    size_t srclen);

status_t isam_record_delete(
    struct isam_txn *txn,
    uint64_t record_id);

/* A cursor is tied to the transaction supplied when it is opened. */
status_t isam_cursor_open(
    struct isam_txn *txn,
    uint32_t index_id,
    uint32_t order,
    struct isam_cursor **out_cursor);

status_t isam_cursor_find(
    struct isam_cursor *cursor,
    const void *key,
    size_t keylen);

status_t isam_cursor_first(struct isam_cursor *cursor);
status_t isam_cursor_next(struct isam_cursor *cursor);
status_t isam_cursor_prev(struct isam_cursor *cursor);

status_t isam_cursor_get(
    struct isam_cursor *cursor,
    uint64_t *out_record_id,
    void *dest,
    size_t destsize,
    size_t *out_record_len);

status_t isam_cursor_close(struct isam_cursor *cursor);

/* Consistency check is read-only. */
status_t isam_check(const char *path);

#endif
