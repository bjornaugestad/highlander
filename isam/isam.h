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

enum isam_tx_mode {
    ISAM_TXN_READ = 1, ISAM_TXN_WRITE = 2
};

enum isam_mode {
    ISAM_FIRST, ISAM_LAST, ISAM_CURR, ISAM_NEXT, ISAM_PREV,
    ISAM_EQ, ISAM_GT, ISAM_GE
};

/* Combine key flags only. See isam_schema_add_index_part. */
enum isam_key_flags {
    ISAM_KEY_BYTES = 1,
    ISAM_KEY_UINT = 2,
    ISAM_KEY_SINT = 3,
    ISAM_KEY_BIG_ENDIAN = 0x10,
    ISAM_KEY_LITTLE_ENDIAN = 0x20,
    ISAM_KEY_DESCENDING = 0x80
};

enum isam_index_flags {
    ISAM_INDEX_UNIQUE = 1, ISAM_INDEX_DUPLICATES = 2
};

/* Cursor selector 0 has no schema definition. */
#define ISAM_INDEX_PHYSICAL     UINT32_C(0)
#define ISAM_INDEX_PRIMARY      UINT32_C(1)
#define ISAM_MAX_INDEXES        UINT32_C(64)
#define ISAM_MAX_KEY_PARTS      UINT32_C(16)

struct isam_key_part {
    uint64_t record_offset;
    size_t part_len;
    enum isam_key_flags key_type;
    bool descending;
    enum isam_key_flags byte_order;  /* Zero for byte keys. */
};

/*
 * Functions returning status_t return success or failure.
 * Failure returns set errno through fail(cause). Success does not promise
 * to clear errno.
 */

/* Optional build input. Zero unused slots. Index IDs may have gaps.
 * Slot zero is reserved. Fill parts consecutively from position zero.
 * Use the base key type, descending and byte_order separately.
 * Zero integer byte_order selects native order at build time.
 * Part bounds and widths follow isam_schema_add_index_part. */
struct isam_index_spec {
    enum isam_index_flags flags;
    struct isam_key_part parts[ISAM_MAX_KEY_PARTS];
};

struct isam_table_spec {
    const char *name;
    size_t min_len;
    size_t max_len;
    struct isam_index_spec indexes[ISAM_MAX_INDEXES + 1];
};

/* Index definitions are owned by the schema object. */
struct isam_schema *isam_schema_new(size_t min_len, size_t max_len);
/* Accepts NULL. */
void isam_schema_free(struct isam_schema *p);

size_t isam_schema_get_min_len(const struct isam_schema *p);
size_t isam_schema_get_max_len(const struct isam_schema *p);

/*
 * Add the optional primary at ID 1. Return EEXIST if already defined.
 * A file build requires UNIQUE for the primary. Secondary indexes
 * accept UNIQUE or DUPLICATES.
 */
status_t isam_schema_add_primary(struct isam_schema *p,
    enum isam_index_flags flags);

/*
 * Allocate the first free secondary ID from 2 through ISAM_MAX_INDEXES.
 * Return ENOSPC when full. On failure, leave out_index_id unchanged.
 */
status_t isam_schema_add_index(
    struct isam_schema *p,
    enum isam_index_flags flags,
    uint32_t *out_index_id);

/*
 * index_id must be in 1..ISAM_MAX_INDEXES.
 * Return the borrowed index, or NULL for an unused slot (not an error).
 * Index definitions remain valid until the schema is freed.
 */
const struct isam_index_def *isam_schema_get_index(
    const struct isam_schema *p,
    uint32_t index_id);

enum isam_index_flags isam_index_def_get_flags(
    const struct isam_index_def *p);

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
    enum isam_key_flags key_type);

size_t isam_index_def_get_nparts(const struct isam_index_def *p);

/* part_id must be less than nparts. The returned part is borrowed. */
const struct isam_key_part *isam_index_def_get_part(
    const struct isam_index_def *p,
    size_t part_id);

/* An environment is the transaction domain for multiple files. */
/* Open allocates a handle or returns NULL with errno set.
 * Open for exclusive writing or shared reading. Conflicts give EBUSY.
 * Close files first. Environment close consumes the handle even on
 * error. Only errno survives environment open or close failure. */
struct isam_env *isam_env_open(const char *path);
struct isam_env *isam_env_open_readonly(const char *path);
bool isam_env_is_readonly(const struct isam_env *p);
status_t isam_env_close(struct isam_env *p);

/*
 * Build creates a file and returns it open, or NULL with errno set.
 * Borrow the schema only during build and the environment until close.
 * Supply a base name without an extension. Build adds .dat and .idx
 * under the environment path, exclusively. Subdirectories must
 * already exist. Path resolution is not a security boundary.
 * Persist all complete fixed-length index definitions. An index with
 * no parts fails with EINVAL. Variable lengths remain unsupported.
 */
struct isam_file *isam_file_build(
    struct isam_env *p,
    const char *name,
    const struct isam_schema *schema);

/* Same build contract. Borrow the table only for this call. */
struct isam_file *isam_file_build_from_spec(
    struct isam_env *p,
    const struct isam_table_spec *table);

/* Open uses the same path rules as build, and borrows env until close.
 * Both components must exist with matching record lengths. No shared
 * identity is stored. Open returns NULL on error. Separate worker
 * handles in one open environment may open, close, access records,
 * scan physical slots and allocate application IDs concurrently.
 * Each call protects the pair. No snapshot spans calls. One worker
 * owns a handle and its cursors. Keep names stable and exclude
 * create, offline maintenance and uncoordinated external writes.
 * Conflicting active components, including aliases, return EBUSY.
 * A mutation that fails after attempting a write keeps its original
 * error. Further record, cursor I/O, ID and open calls on the active
 * pair fail with EIO. Close remains available. Last detach forgets
 * the failure. Stop using the pair until verified or recovered.
 */
struct isam_file *isam_file_open(
    struct isam_env *env,
    const char *name);
/* EBUSY leaves the file open while cursors borrow it. Otherwise
 * close consumes the file handle even if an underlying close fails. */
status_t isam_file_close(struct isam_file *p);

/* Borrow the open file's read-only schema. The schema, definitions
 * and parts remain valid until the file becomes closed. EBUSY on
 * close preserves them. Do not free these borrowed objects. */
const struct isam_schema *isam_file_get_schema(const struct isam_file *p);

/* Handle ownership after failed commit or rollback is still open. */
status_t isam_tx_begin(
    struct isam_env *p,
    enum isam_tx_mode mode,
    struct isam_txn **out_txn);

status_t isam_tx_commit(struct isam_txn *p);
status_t isam_tx_rollback(struct isam_txn *p);

/* Per-file application IDs, independent of reusable slot numbers.
 * The first ID is 1. Handles share a reservation of up to 16 IDs.
 * Last close or process exit discards unused IDs.
 * On failure leave out_id unchanged. Gaps are possible. EOVERFLOW
 * means exhaustion. The caller stores the ID in the record. */
status_t isam_unique_id(struct isam_file *p, uint64_t *out_id);

/* Raise the next application ID to at least first (positive). */
status_t isam_set_unique(struct isam_file *p, uint64_t first);

/* Record IDs may be reused after deletion. Indexed insert requires
 * all indexes to be unique and each key to fit in 240 bytes. Return
 * EEXIST before writing for a duplicate, E2BIG for a wider key.
 * Duplicate-enabled indexes and indexed slot delete remain
 * unsupported (ENOTSUP). Physical reads remain available. */
/*
 * All fixed-length transfers use the open file record size. The caller
 * must provide at least that many readable or writable bytes.
 * Insert leaves out_record_id unchanged on failure.
 * Reuse deleted slots in LIFO order before appending. A failed insert
 * may lose a free ID or leave partial data. No rollback or power-loss
 * durability is guaranteed.
 */
status_t isam_record_insert(
    struct isam_file *p,
    const void *src,
    uint64_t *out_record_id);

status_t isam_tx_record_insert(
    struct isam_txn *p,
    struct isam_file *file,
    const void *src,
    uint64_t *out_record_id);

/*
 * Read one fixed-length record. Leave trailing bytes untouched.
 * Return ENOENT for an absent or deleted ID (including zero) and EIO
 * for malformed geometry or slot state. A payload I/O error may
 * leave dest partially modified. The file is never modified.
 */
status_t isam_record_get(
    struct isam_file *p,
    uint64_t record_id,
    void *dest);

/* Exact lookup by a unique index (1..ISAM_MAX_INDEXES).
 * Set every byte of the selected fields in record, including padding
 * in fixed byte strings. Success replaces record with the full row
 * and sets out_record_id. No cursor moves. A miss (ENOENT) leaves
 * both unchanged. EINVAL for an undefined index, ENOTSUP for a
 * duplicate-enabled index, E2BIG for keys over 240 bytes.
 * A stale hit gives EIO. Discard record on read or validation error.
 * Use separate storage for out_record_id, unchanged on any failure.
 */
status_t isam_record_find(
    struct isam_file *p,
    uint32_t index_id,
    void *record,
    uint64_t *out_record_id);

status_t isam_tx_record_get(
    struct isam_txn *p,
    struct isam_file *file,
    uint64_t record_id,
    void *dest);

/*
 * Replace the payload of an existing fixed-length record in an open file.
 * Return ENOENT for an absent or deleted ID and EIO for invalid geometry
 * or slot state. Indexed files require a unique primary. A different
 * primary in the replacement gives EINVAL. The slot stays live and
 * the data file keeps its size. Index trees can grow or shrink. An I/O
 * failure may leave the payload partly modified. No rollback is supported.
 */
status_t isam_record_update(
    struct isam_file *p,
    uint64_t record_id,
    const void *src);

/* Select by the complete primary in the replacement. A missing row
 * gives ENOENT. Indexed updates require a primary and unique indexes
 * of up to 240 bytes. Conflicts give EEXIST before writing. */
status_t isam_record_update_key(struct isam_file *p, const void *record);

status_t isam_tx_record_update(
    struct isam_txn *p,
    struct isam_file *file,
    uint64_t record_id,
    const void *src);

/*
 * Unindexed files only. Mark the live slot deleted and push
 * its ID onto the free list. Payload bytes remain readable in
 * the raw file until reuse. Absent or deleted IDs return ENOENT.
 * Invalid geometry or state returns EIO. A failed free-list update
 * can leave an unlisted deleted slot. No rollback or sync is guaranteed.
 */
status_t isam_record_delete(
    struct isam_file *p,
    uint64_t record_id);

/* Delete by complete unique primary key in a record buffer. Ignore
 * other fields. Remove every index entry under the same write lock.
 * Missing primary: EINVAL. Missing row: ENOENT. Only unique indexes
 * up to 240 bytes are supported. No rollback or sync guarantee. */
status_t isam_record_delete_key(struct isam_file *p, const void *record);

status_t isam_tx_record_delete(
    struct isam_txn *p,
    struct isam_file *file,
    uint64_t record_id);

/* Select physical order or a defined unique index. One worker owns the cursor.
 * Open borrows the file until close and starts without a position. */
struct isam_cursor *isam_cursor_open(
    struct isam_file *file,
    uint32_t index_id);

/* Position without fetching a payload. FIRST and LAST ignore record
 * and keylen. Pass NULL and zero. On a unique index, EQ, GT and GE
 * use fields at their record offsets. keylen counts significant bytes
 * in the packed key. Zero means the entire key. A prefix may end
 * inside a byte part, never inside an integer (ENOTSUP). Longer than
 * the full key gives EINVAL. EQ and GE select the first matching key
 * if present. GT skips the entire matching group in index order.
 * The prefix does not constrain subsequent reads.
 * The first CURR, NEXT or PREV reads the selected live slot. */
status_t isam_cursor_start(
    struct isam_cursor *p,
    const void *record,
    size_t keylen,
    enum isam_mode mode);

/* Select and read under one pair lock. FIRST and LAST restart at
 * either end. NEXT and PREV move after the first read. CURR rereads
 * the current slot. Unpositioned relative reads give ENODATA.
 * EQ, GT and GE use all key fields of record and fetch the hit directly.
 * Keyed operations on physical cursors return ENOTSUP. A search miss or
 * exhaustion gives ENOENT and clears the position. Deleted physical slots
 * give ENOENT on CURR and remain anchors for movement. Reuse is
 * visible between calls. Indexed CURR returns ENOENT for a missing
 * key or changed slot. Keep the anchor for NEXT and PREV. Identical
 * key and slot reuse cannot be detected. I/O errors preserve position.
 * Supply a full record buffer. Discard its contents on read error.
 * out_record_id may be NULL and is only written on success. */
status_t isam_cursor_read(
    struct isam_cursor *p,
    void *record,
    uint64_t *out_record_id,
    enum isam_mode mode);


/* Release the file reference. Close consumes the cursor. */
status_t isam_cursor_close(struct isam_cursor *p);

/*
 * Validate data file metadata, geometry and slot states without reading
 * slot payloads. The caller must exclude writers.
 * Use the backend and diagnostics of the open environment p. The path
 * names the data file directly, independent of the environment root.
 */
status_t isam_check(struct isam_env *p, const char *path);

#endif
