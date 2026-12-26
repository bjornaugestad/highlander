# Public API review (0052c1)


Historical review. 0052c2 implements physical start and combined read.
For the accepted PREV rule see HI-API-006 in REQUIREMENTS.md.
Baseline [0052c](https://github.com/bjornaugestad/highlander/commit/b8c1466867e9e4d62402d3918d104740f1165dcd).
The last code change was 0052b. This is a review for discussion.
It changes no functions, locking, file formats or recovery guarantees.

The reference is the October 2001 C-ISAM 7.2 Programmer's Manual,
000-7897B, in isam-7.2.pdf. Page numbers are printed pages.
The inventory covers all 44 isam_* function declarations in isam.h
and all 36 file manipulation functions listed on 8-1 and 8-2.
The counts measure different things. Highlander exposes constructors
and inspectors where C-ISAM exposes fields, modes and globals.
Eight Highlander calls always fail with ENOSYS. Other calls have
limits described below. No ABI or file compatibility is intended.

## What matters first

1. Fix the scan loop. A successful move and fetch currently take two
   separate read locks. A writer can run between them. Adopt the
   agreed single-call read and remove direction at open.
2. Before indexed delete, decide how callers identify a row across
   calls. A reusable slot can refer to a different user.
3. Review the seven transaction placeholders together before WAL.
   They have no transaction-aware indexed search or cursor path.
4. Keep independent environments, explicit cursors, the optional
   static schema and separate application ID allocation. Each serves
   a concrete worker or application requirement.

## Cursor contract

### Reference and current code

C-ISAM selects an access path on isopen (8-45) or isstart (8-61 to
8-62). isread (1-28 to 1-30, 8-46 to 8-48) reads in either direction.
ISFIRST then ISNEXT scans forward. ISLAST then ISPREV scans backward.
IDESC belongs to a key part (2-7 to 2-8). It determines comparison
order even when a caller changes traversal direction mid-scan.

isstart establishes a starting point without returning the record.
Either ISCURR or the initial ISNEXT reads the selected row (8-47).
The example on 7-16 uses ISCURR first. A failed start still selects
the index. Length zero means the full key. A positive prefix length
applies to positioning. Subsequent keyed reads use the full key.
ISKEEPLOCK concerns automatic record locks, not a tree page latch.

Today isam_cursor_open takes an order and accepts only selector 0.
isam_cursor_first, isam_cursor_last, isam_cursor_next and
isam_cursor_prev position a physical slot. isam_cursor_get calls
isam_record_get separately. isam_cursor_find returns ENOSYS.
isam_cursor_close drops the file reference. See isam_cursor.c,
isam_record.c and the scan loop in isam_bench.c. The 0051l change
removed caller serialization in worker tests. It did not combine
these two operations.

### Proposed interface for review

Retain one worker-owned cursor per independent position. Select the
index once. A second cursor can use the same file. No operation on
one cursor changes another. The following signatures are sketches.

```c
struct isam_cursor *isam_cursor_open(struct isam_file *file,
    uint32_t index_id);
status_t isam_cursor_start(struct isam_cursor *p, const void *record,
    size_t keylen, enum isam_mode mode);
status_t isam_cursor_read(struct isam_cursor *p, void *record,
    uint64_t *out_record_id, enum isam_mode mode);
status_t isam_cursor_close(struct isam_cursor *p);
```

Use one mode vocabulary. Avoid two overlapping C enums with the
same constants. Keep internal tree bounds separate if useful.

| Operation | Modes | Effect |
| --- | --- | --- |
| start | FIRST, LAST, EQ, GT, GE | Select a pending row, no payload returned |
| read | FIRST, LAST | Fetch an extreme immediately |
| read | NEXT, PREV, CURR | Move or reread in the selected order |
| read | EQ, GT, GE | Use all selected fields in the record and return the matching row |

Keep LT and LE inside the tree for now. They already work there.
Use isam_record_get for physical slot lookup. Reject keyed modes on
physical scans in the first iteration. Omit start from the first
code patch if only full-key read modes are needed. There is no
reason to publish another stub.

The 0052c proposal to position and call get separately is superseded
by the decision to combine movement and reading. Review these details
before implementation. They replace the suggested tests in 0052c
where the two designs disagree.

1. Opening is unpositioned. Start a complete scan with read FIRST
   or LAST. A bare NEXT after open has no current row. The manual
   examples do not justify assuming implicit FIRST.
2. With 10, 20, 30, start GE 12 selects 20. In separate runs CURR
   and NEXT first return 20. After either successful read NEXT
   returns 30. CURR rereads 20 without advancing. By contrast read
   GE 12 returns 20 directly and the following NEXT returns 30.
3. Proposed rule for PREV immediately after start GE 12 is to read
   10. The cited ISCURR/ISNEXT rule does not settle PREV. Test
   direction reversal and both ends explicitly.
4. Map clean exhaustion and a search miss to ENOENT, clearing
   position. Use ENODATA for a relative read without position.
   C-ISAM distinguishes EENDFILE, ENOREC and ENOCURR (8-48, Appendix
   C). Keep index selection on a failed search. Preserve position
   and caller slot on I/O failure. Discard a partially read buffer.
5. Use one pair read lock per read. Locate, fetch, validate and
   publish the new position and output slot before unlocking. Reuse
   locked helpers. Do not call another public locking operation.
   No lock survives a normal call. There is no cross-call snapshot.
6. Keep the matched key and slot, never a borrowed page pointer.
   Resume with a strict bound on the actual hit. Re-read tree
   metadata after a possible split. Add the slot as tie breaker
   when duplicate traversal is supported. Use a fresh descent first
   and measure before caching a path.
7. A start followed by read is still two calls. Before enabling
   indexed deletion, specify what happens if the pending pair
   disappears. Proposed CURR reports ENOENT, NEXT resumes after
   the saved pair. Never return an unrelated occupant of its slot.
   Distinguish this from a live index entry pointing to bad data.

For comments ordered by (user_id, id), a single read GT (7, 20)
can resume a page even after comment 20 disappears. Stop before
emitting a row with user_id different from 7. A prefix selects a
starting point, not a range filter. Defer partial integer fields.
A three-byte prefix of a 32-byte name can match both boa and boat.
For exact lookup initialize the entire field, including padding.

Migrate the benchmark, physical scan, handle, diagnostic, wrap and
worker tests together. Check an empty scan, early close, read-only
reopen, repeated CURR, leaf boundaries, descending parts, interrupted
I/O and a writer paused during the combined read. Count lock calls
per returned row and the final failed read separately. A reduction
in lock calls does not predict a proportional throughput gain.

## Records and identity

| Public call | C-ISAM reference | Assessment |
| --- | --- | --- |
| isam_record_insert | iswrite 8-68, iswrcurr 8-66 | Maintain indexes inside the library. Return the slot explicitly. Never reposition an independent cursor. |
| isam_record_get | isread 8-47 with physical order and isrecnum | Keep direct slot access. A slot identifies its present occupant. |
| isam_record_find | isread ISEQUAL 8-46 to 8-48 | Keep the one-call unique lookup without cursor allocation. Share its implementation with keyed reads. |
| isam_record_update | isrewrec 8-55 | Replaces a physical slot. Indexed updates still return ENOTSUP. |
| isam_record_delete | isdelrec 8-30 | Deletes a physical slot. Indexed deletes still return ENOTSUP. |

The 8-47 note about reading after iswrite and the explicit current
record descriptions on 8-66 and 8-68 are hard to reconcile. Do not
infer a cursor side effect. Highlander has no file-wide current row.

The missing distinction is how a caller identifies the mutation
target. isrewrite (8-56) and isdelete (8-26) use a unique primary
key. isrewcurr (8-53) and isdelcurr (8-25) use current position.
isrewrec and isdelrec use a record number. C-ISAM permits changing
a primary key through isrewcurr and isrewrec (1-26). Highlander
requires a unique, immutable primary when present. This is a Beep
decision. Referential integrity stays in the application.

### A concrete race to prevent

1. A finds user 42 in slot 9 and releases the read lock.
2. B deletes user 42 and inserts user 81 into slot 9.
3. A deletes slot 9. Even with perfect per-call locking, this
   deletes user 81. Immutability cannot protect a slot-only delete.

This schedule is already possible using physical reads and writes
on unindexed files. The indexed version is an acceptance case for
future code. Before indexed mutation, prefer a primary-key delete
and rewrite with lookup and mutation under one write lock. Retain
slot operations for callers managing physical identity. Alternatively
require transaction protection across the calls once available.
A primary key can itself be reused. Beep should avoid reassigning
user IDs. Key-based targeting alone cannot prevent lost updates
to the same user after an earlier read.

Test with barriers and actual slot reuse. A delete by the old ID
must miss and leave user 81 and all its indexes intact. Inject a
conflict on the last unique secondary before the first write.
Do not add all three C-ISAM mutation families speculatively.

### Application numbers

isam_unique_id and isam_set_unique correspond to isuniqueid (8-64)
and issetunique (8-60). Keep separate, monotone per-file allocation.
The caller places the value in the record. Highlander uses uint64_t
and sets a floor for the next issue. Setting 100 with a lower counter
makes 100 the next result. Document this precisely when importing
data. Neither a slot nor a generated value enforces uniqueness by
itself. The manual excludes both counter calls from rollback but
supports recovery. Preserve gaps and test restart before promising
the same durability.

## Files, definitions and administration

| Highlander | C-ISAM reference | Assessment |
| --- | --- | --- |
| isam_env_open, isam_env_open_readonly, isam_env_is_readonly, isam_env_close | No direct equivalent. Compare isopen 8-44 and iscleanup 8-19. | Keep multiple independent environments. Close files first. Never add global cleanup for commit durability. |
| isam_file_build, isam_file_build_from_spec | isbuild 8-16 to 8-18 | Exclusive creation returns an open handle. Both routes converge on one builder. |
| isam_file_open, isam_file_close | isopen 8-44 to 8-45, isclose 8-20 | Open existing only. Close consumes the handle except EBUSY for a live cursor. Keep file and cursor lifetime explicit. |
| isam_schema_new, isam_schema_free | Caller-owned keydesc, 2-6 to 2-9 | Keep incremental definitions and optional const table descriptions. |
| isam_schema_add_primary, isam_schema_add_index, isam_schema_add_index_part | isbuild, isaddindex 8-10 | These edit a schema before build. They cannot add an index to existing records. |
| isam_file_get_schema, isam_schema_get_min_len, isam_schema_get_max_len, isam_schema_get_index | isindexinfo 8-35 to 8-36 | Borrow an immutable schema. Iterate slots 1 through 64, allowing holes. C-ISAM numbers can change. |
| isam_index_def_get_flags, isam_index_def_get_nparts, isam_index_def_get_part | keydesc and keypart, 2-6 to 2-9 | Keep read-only inspection. A part number is zero-based. Index 0 selects physical order. |
| isam_check | bcheck utility, Appendix A | Public check takes a direct .dat path and skips payloads. The CLI takes a base name and invokes private paired verification. |

1. C-ISAM permits adding indexes to populated files and dropping
   secondary indexes with isdelindex (8-28). Plan offline build and
   validation first. Do not give schema setters hidden file effects.
2. C-ISAM 8-10 describes no fixed index count and typical limits of
   eight parts and 120 bytes. Keep 64 indexes and 16 parts here.
   The tree limit is 240 bytes. Today build can accept a 241-byte
   key and the first insert or find fails with E2BIG. Prefer checking
   the tree limit before creating either component. This would change
   check_vote_insert. Review how to handle existing wide definitions.
3. Similarly, a schema can describe a duplicate primary, rejected
   at build, or duplicate secondaries, which disable all inserts.
   Keep duplicate secondary support on the roadmap. Make restrictions
   visible at build time before declaring this API stable.
4. Fixed records follow the file-defined length. Confirm that the
   open schema matches the C layout before access. Size alone cannot
   detect reordered fields. Preserve the fixed API. For variable
   records specify actual length and buffer capacity per call, replacing
   global isreclen. C-ISAM 8-10 permits keys only in the fixed prefix.
   Variable-length storage is still planned.
5. For startup verification use the same paired checks as bcheck.
   Consider exposing that operation with a base name and explicit
   exclusion rules. A successful isam_check cannot certify the index.
6. Defer iscluster (8-21), iserase (8-31), isrename (8-52) and
   isaudit (8-12) until there is a maintenance use case. isflush
   (8-32) hands buffered pages to the OS. It is no commit protocol.
7. C-ISAM's isglsversion (8-33), islanginfo (8-38), isnlsversion
   (8-42), conversion and decimal routines (8-70 to 8-107) have no
   public equivalents. Keep byte strings and signed and unsigned
   integers with explicit order. Internal collation experiments
   do not give persisted indexes public locale support.

## Concurrency, transactions and errors

C-ISAM combines per-file access, locking, length and logging flags.
Highlander currently admits one writable environment or shared
read-only environments for a directory. Each worker uses its own
handle. A pair latch covers .dat and .idx for one operation. This
does not provide C-ISAM multi-process record locking. islock (8-39),
isunlock (8-65), isrelease (8-51) and the lock options on isread
have no public equivalents. Keep protected reads as the default.
Do not map a transaction lock onto cursor lifetime. C-ISAM isclose
(8-20) explicitly retains transaction locks until commit or rollback.

All seven calls in isam_tx.c are placeholders.

1. isam_tx_begin, isam_tx_commit and isam_tx_rollback correspond
   to isbegin (8-14), iscommit (8-23) and isrollback (8-58).
   Keep an explicit transaction object for concurrent workers.
   Decide failure ownership before implementation. A failed commit
   must not silently imply a successful rollback.
2. isam_tx_record_insert, isam_tx_record_get, isam_tx_record_update
   and isam_tx_record_delete duplicate the ordinary CRUD surface.
   There is no matching indexed find or cursor. Review one explicit
   binding model before adding more variants. No thread-global
   current transaction. Cover two environments on one thread.
3. C-ISAM has islogopen (8-41), islogclose (8-40), ISTRANS,
   ISNOLOG and isrecover (8-50). Our one-WAL-per-environment plan
   is still a proposal. The 0051m failed-pair flag lasts only while
   attached. Reopening cannot replace recovery. Test a multi-table
   transaction, abort, restart and durable ID allocation separately.

isam_last_error borrows per-thread, per-environment I/O detail.
Keep errno and explicit outputs for IDs and lengths instead of
iserrno, iserrio, isrecnum and isreclen (Appendices C and F).
Copy details before the next fallible call on that environment.
No detail is guaranteed for a logical miss. Keep the project status_t
convention for now. The generic success, failure and fail names
in a standalone public header merit an integration compile test
with Highlander headers before release.

## Suggested sequence

1. Agree on the read modes and first-read rules. Migrate physical
   scans and all callers in one tested patch. Count lock acquisitions.
2. Add full-key unique scans and test both directions under splits.
   Add start for prefixes after deciding partial-field semantics.
3. Settle mutation identity before indexed delete and update.
4. Exercise users and comments. Then settle transaction binding,
   WAL and recovery. Keep optional facilities out of these patches.
