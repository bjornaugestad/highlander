#ifndef ISAM_H
#define ISAM_H

/* Draft public API. Contracts and numeric limits remain under review. */

#include <stdint.h>
#include <sys/types.h>
#include <stdbool.h>
#include <stddef.h>
#include <assert.h>
#include <errno.h>

typedef struct metastatus *status_t;

#define success ((status_t)1)
#define failure ((status_t)0)

__attribute__((warn_unused_result))
static inline status_t fail(int cause)
{
    assert(cause != 0);

    errno = cause;
    return failure;
}

/* Backend operations, independent of the system calls used. */
enum isam_io_operation {
    ISAM_IO_NONE,
    ISAM_IO_OPEN,
    ISAM_IO_CREATE,
    ISAM_IO_IDENTIFY,
    ISAM_IO_LOCK,
    ISAM_IO_SIZE,
    ISAM_IO_READ,
    ISAM_IO_WRITE,
    ISAM_IO_SYNC,
    ISAM_IO_CLOSE
};

enum isam_component {
    ISAM_COMPONENT_DIR,
    ISAM_COMPONENT_DAT,
    ISAM_COMPONENT_IDX
};

struct isam_error {
    int cause;  /* Original errno. */
    enum isam_io_operation operation;
    enum isam_component component;
    off_t offset;
};

/* Opaque abstract data types. Their representations are private. */
struct isam_env;
struct isam_file;
struct isam_txn;
struct isam_cursor;
struct isam_schema;
struct isam_index_def;

/* The calling thread borrows the diagnostic until its next fallible
 * call on p, thread exit or environment destruction. Inspection
 * preserves errno. NULL means no I/O details are available. The offset is the
 * first untransferred byte for reads and writes, -1 otherwise. */
const struct isam_error *isam_last_error(const struct isam_env *p);

#define ISAM_TXN_READ           UINT32_C(1)
#define ISAM_TXN_WRITE          UINT32_C(2)

#define ISAM_CURSOR_ASCENDING   UINT32_C(1)
#define ISAM_CURSOR_DESCENDING  UINT32_C(2)

enum isam_seek {
    ISAM_EQ, ISAM_GT, ISAM_GE, ISAM_LT, ISAM_LE
};

#define ISAM_KEY_BYTES          UINT32_C(1)
#define ISAM_KEY_UINT           UINT32_C(2)
#define ISAM_KEY_SINT           UINT32_C(3)
#define ISAM_KEY_BIG_ENDIAN     UINT32_C(0x10)
#define ISAM_KEY_LITTLE_ENDIAN  UINT32_C(0x20)
#define ISAM_KEY_DESCENDING     UINT32_C(0x80)

#define ISAM_INDEX_UNIQUE       UINT32_C(1)
#define ISAM_INDEX_DUPLICATES   UINT32_C(2)

/* Cursor selector 0 has no schema definition. */
#define ISAM_INDEX_PHYSICAL     UINT32_C(0)
#define ISAM_INDEX_PRIMARY      UINT32_C(1)
#define ISAM_MAX_INDEXES        UINT32_C(64)
#define ISAM_MAX_KEY_PARTS      UINT32_C(16)

struct isam_key_part {
    uint64_t record_offset;
    size_t part_len;
    uint32_t key_type;
    bool descending;
    uint32_t byte_order;  /* Resolved integer order, zero for byte keys. */
};

/*
 * Functions returning status_t return success or failure.
 * Failure returns set errno through fail(cause). Success does not promise
 * to clear errno.
 */

/* Index definitions are owned by the schema object. */
struct isam_schema *isam_schema_new(size_t min_len, size_t max_len);
void isam_schema_free(struct isam_schema *p);

size_t isam_schema_get_min_len(const struct isam_schema *p);
size_t isam_schema_get_max_len(const struct isam_schema *p);

/*
 * Add the optional primary at ID 1. Return EEXIST if already defined.
 * Both primary and secondary indexes accept UNIQUE or DUPLICATES.
 */
status_t isam_schema_add_primary(struct isam_schema *p, uint32_t flags);

/*
 * Allocate the first free secondary ID from 2 through ISAM_MAX_INDEXES.
 * Return ENOSPC when full. On failure, leave out_index_id unchanged.
 */
status_t isam_schema_add_index(
    struct isam_schema *p,
    uint32_t flags,
    uint32_t *out_index_id);

/*
 * index_id must be in 1..ISAM_MAX_INDEXES.
 * Return the borrowed index, or NULL for an unused slot (not an error).
 * Index definitions remain valid until the schema is freed.
 */
const struct isam_index_def *isam_schema_get_index(
    const struct isam_schema *p,
    uint32_t index_id);

uint32_t isam_index_def_get_flags(const struct isam_index_def *p);

/*
 * Append a key part to an existing index in comparison order.
 * Pass a base type for ascending order or combine it with
 * ISAM_KEY_DESCENDING using bitwise OR. The returned descriptor
 * exposes the base type and descending flag separately.
 * part_len must be nonzero and the entire part must fit in the
 * shortest permitted record. Integer parts must be 1, 2, 4 or 8
 * bytes long. Integer fields default to native byte order. Specify
 * ISAM_KEY_BIG_ENDIAN or ISAM_KEY_LITTLE_ENDIAN for serialized
 * fields. Use at most one byte order, and only on integers.
 * Return ENOSPC when full or EOVERFLOW if the total key length
 * cannot fit in size_t. On failure the index remains unchanged.
 */
status_t isam_schema_add_index_part(
    struct isam_schema *p,
    uint32_t index_id,
    uint64_t record_offset,
    size_t part_len,
    uint32_t key_type);

size_t isam_index_def_get_nparts(const struct isam_index_def *p);

/* part_id must be less than nparts. The returned part is borrowed. */
const struct isam_key_part *isam_index_def_get_part(
    const struct isam_index_def *p,
    size_t part_id);

/* An environment is the transaction domain for multiple files. */
/* new returns a closed object or NULL with errno set. */
struct isam_env *isam_env_new(void);
/* free requires a closed object. */
void isam_env_free(struct isam_env *p);
/* Open a closed object for exclusive read/write or shared read-only
 * use. A conflicting owner returns EBUSY. Failure leaves it closed.
 * Mode is fixed until close. Query only while open. Read-only rejects
 * file creation, CRUD writes and both ID operations with EROFS. */
status_t isam_env_open(struct isam_env *p, const char *path);
status_t isam_env_open_readonly(struct isam_env *p, const char *path);
bool isam_env_is_readonly(const struct isam_env *p);
status_t isam_env_close(struct isam_env *p);

/*
 * File creation borrows the schema description and the open environment.
 * Supply a base name without an extension. Create adds .dat and .idx
 * under the environment path, exclusively. Subdirectories must
 * already exist. Path resolution is not a security boundary.
 * Persist all complete fixed-length index definitions. An index with
 * no parts fails with EINVAL. Variable lengths remain unsupported.
 */
status_t isam_file_create(
    struct isam_env *p,
    const char *name,
    const struct isam_schema *schema);

/* A new file object is closed. Free requires a closed object. */
struct isam_file *isam_file_new(void);
void isam_file_free(struct isam_file *p);

/* Open uses the same path rules as create, and borrows env until close.
 * Both components must exist with matching record lengths. No shared
 * identity is stored. Failed open leaves p closed. Separate worker
 * handles in one open environment may open, close, access records,
 * scan physical slots and allocate application IDs concurrently.
 * Each call protects the pair. No snapshot spans calls. One worker
 * owns a handle and its cursors. Keep names stable and exclude
 * create, offline maintenance and uncoordinated external writes.
 * Conflicting active components, including aliases, return EBUSY.
 */
status_t isam_file_open(
    struct isam_file *p,
    struct isam_env *env,
    const char *name);
/* EBUSY leaves the file open while cursors borrow it. Otherwise
 * close leaves the file closed even if an underlying close fails. */
status_t isam_file_close(struct isam_file *p);

/* Borrow the open file's read-only schema. The schema, definitions
 * and parts remain valid until the file becomes closed. EBUSY on
 * close preserves them. Do not free these borrowed objects. */
const struct isam_schema *isam_file_get_schema(const struct isam_file *p);

/* Handle ownership after failed commit or rollback is still open. */
status_t isam_tx_begin(
    struct isam_env *p,
    uint32_t mode,
    struct isam_txn **out_txn);

status_t isam_tx_commit(struct isam_txn *p);
status_t isam_tx_rollback(struct isam_txn *p);

/* Per-file application IDs, independent of reusable slot numbers.
 * The first ID is 1.
 * On failure leave out_id unchanged. Gaps are possible. EOVERFLOW
 * means exhaustion. The caller stores the ID in the record. */
status_t isam_unique_id(struct isam_file *p, uint64_t *out_id);

/* Raise the next application ID to at least first (positive). */
status_t isam_set_unique(struct isam_file *p, uint64_t first);

/* Record IDs may be reused after deletion. Until index maintenance
 * is implemented, insert, update and delete return ENOTSUP on files
 * with any index definition. Physical reads remain available. */
/*
 * Insert a fixed-length record into an open file. srclen must match
 * the file record length. On failure, out_record_id is unchanged.
 * Reuse deleted slots in LIFO order before appending. A failed insert
 * may lose a free ID or leave partial data. No rollback or power-loss
 * durability is guaranteed.
 */
status_t isam_record_insert(
    struct isam_file *p,
    const void *src,
    size_t srclen,
    uint64_t *out_record_id);

status_t isam_tx_record_insert(
    struct isam_txn *p,
    struct isam_file *file,
    const void *src,
    size_t srclen,
    uint64_t *out_record_id);

/*
 * Read a fixed-length record from an open file. On success, write
 * its bytes and length; do not touch unused destination capacity.
 * Return ENOENT for an absent or deleted ID (including zero), ENOBUFS
 * if the destination is too small for a live record, EIO for malformed
 * geometry or slot state.
 * On failure out_record_len is unchanged. A payload I/O error may
 * leave dest partially modified. The file is never modified.
 */
status_t isam_record_get(
    struct isam_file *p,
    uint64_t record_id,
    void *dest,
    size_t destsize,
    size_t *out_record_len);

status_t isam_tx_record_get(
    struct isam_txn *p,
    struct isam_file *file,
    uint64_t record_id,
    void *dest,
    size_t destsize,
    size_t *out_record_len);

/*
 * Replace the payload of an existing fixed-length record in an open file.
 * srclen must match the configured record length. Return ENOENT for an
 * absent or deleted ID and EIO for invalid geometry or slot state. The ID,
 * file size and slot state are unchanged. An I/O failure may leave the
 * payload partially modified. No rollback is supported.
 */
status_t isam_record_update(
    struct isam_file *p,
    uint64_t record_id,
    const void *src,
    size_t srclen);

status_t isam_tx_record_update(
    struct isam_txn *p,
    struct isam_file *file,
    uint64_t record_id,
    const void *src,
    size_t srclen);

/*
 * Delete a live fixed-length record by marking the slot deleted and
 * pushing its ID onto the free list. Payload bytes remain readable in
 * the raw file until reuse. Absent or deleted IDs return ENOENT.
 * Invalid geometry or state returns EIO. A failed free-list update
 * can leave an unlisted deleted slot. No rollback or sync is guaranteed.
 */
status_t isam_record_delete(
    struct isam_file *p,
    uint64_t record_id);

status_t isam_tx_record_delete(
    struct isam_txn *p,
    struct isam_file *file,
    uint64_t record_id);

/* Ordinary cursors do not require an explicit transaction. */
/* new returns a closed cursor or NULL with errno set. Free only closed
 * cursors. Open borrows an open file until close, without positioning.
 * Only ISAM_INDEX_PHYSICAL is supported. Other indexes return ENOTSUP
 * and leave the cursor closed. Cursors are worker-local. */
struct isam_cursor *isam_cursor_new(void);
void isam_cursor_free(struct isam_cursor *p);
status_t isam_cursor_open(
    struct isam_cursor *p,
    struct isam_file *file,
    uint32_t index_id,
    uint32_t order);

/* Key searches are not implemented (ENOSYS). */
status_t isam_cursor_find(
    struct isam_cursor *p,
    const void *key,
    size_t keylen,
    enum isam_seek seek);

/* Move among live slots in the selected order. Exhaustion clears the
 * position (ENOENT). Other errors preserve it. Without a position,
 * next, prev and get fail with ENODATA. */
status_t isam_cursor_first(struct isam_cursor *p);
status_t isam_cursor_last(struct isam_cursor *p);
status_t isam_cursor_next(struct isam_cursor *p);
status_t isam_cursor_prev(struct isam_cursor *p);

/* Read the current slot without moving. Deletion gives ENOENT until
 * reuse, when get returns the new occupant. Both output scalars are
 * unchanged on failure. Buffer rules match isam_record_get(). */
status_t isam_cursor_get(
    struct isam_cursor *p,
    uint64_t *out_record_id,
    void *dest,
    size_t destsize,
    size_t *out_record_len);

/* Release the file reference. The cursor can be opened again. */
status_t isam_cursor_close(struct isam_cursor *p);

/*
 * Validate data file metadata, geometry and slot states without reading
 * slot payloads. The caller must exclude writers.
 * Use the backend and diagnostics of p (open or closed). The path
 * names the data file directly, independent of the environment root.
 */
status_t isam_check(struct isam_env *p, const char *path);

#endif
