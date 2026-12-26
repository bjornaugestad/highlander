# Highlander ISAM

## Start here

**Current:** 0051k9 (after 0052h). Worker handles share 16 application
IDs per reservation under the file pair write lock. Last close drops
unused values. See HI-UNIQUE-002.

0052h: Castle Bravo races indexed CRUD and checks both
indexes and the physical slots before and after reuse.

0052g: Use isam_record_update_key with the complete
replacement or isam_record_update with the slot and matching primary.
The library maintains all unique indexes. See HI-API-011.

0052f: isam_record_delete_key selects the current row
by primary key and removes all its unique index entries under one
write lock. Indexed CURR reports ENOENT for a missing key or changed
slot. NEXT and PREV can continue. See HI-API-010.

0052e: isam_cursor_start supports prefix searches on
unique indexes. For (user_id, id), pass sizeof user_id to start at
the first comment for that user. Check user_id while scanning.
Keyed reads still use the full key. See HI-API-009.

0052d1: Castle Bravo scans both indexes during splits.

0052d: Physical and unique indexed cursors support
bidirectional reads. Use a defined unique index ID at open. EQ, GT
and GE extract a full key from a record. See HI-API-008. Rebuild
callers. The tree seek enum is now private to isam_node.h.

Run make castle-bravo-index for the indexed phase alone. BRAVO_ROWS
defaults to 4096 (even, 512 to 1000000). Two writers and six readers
race public inserts, exact finds and cursor reads. MT_SEED defaults
to 42. Use zero for the original ordered input. The normal suite uses
512 shuffled rows. A second race uses four writers and four readers.
Each row is updated twice, deleted once and reinserted once. Both
phases end with a paired check and exact scans after reopen.

make castle-bravo runs the indexed phase followed by 0052c3.
The physical test defaults to 100000 rounds. Set BRAVO_ROUNDS and
MT_SEED to override the defaults. The seed selects cursor modes
and slot order. Thread scheduling and the observed positions can
differ between runs.
The normal suite runs 4400 rounds. See HI-API-006 and DESIGN.md.

0052c2a: Rebuild callers using the public header.
Transaction modes, index policies and key flags have separate enum
types. Enable -Werror=enum-conversion in application builds to catch
direct mixups. See HI-API-007 and isam_flags_test.sh.

Physical cursors support bidirectional reads.
Open with a file and ISAM_INDEX_PHYSICAL. Use isam_cursor_read
with ISAM_FIRST then ISAM_NEXT, or ISAM_LAST then ISAM_PREV.
See HI-API-006 for start, CURR, exhaustion and restart.
[API review](API-REVIEW.md) records the earlier proposal.
Recreate scratch pairs. The library rejects earlier .idx versions.
The library disk formats are unchanged. The hello example now stores
a uint64_t ID before the text. Use a fresh directory for this schema.

Read [AGENTS.md](AGENTS.md) first. Use [TODO.md](TODO.md) for task
order, [REQUIREMENTS.md](REQUIREMENTS.md) for observable behavior and
[DESIGN.md](DESIGN.md) for decisions. Verify HEAD, then check the
source and tests before assuming a proposal has shipped. Keep this
summary current when closing a milestone.
See [PROJECT-PLAN.md](PROJECT-PLAN.md) for the proposed sequence
from the allocator to a standalone release and Beep trials.

### What works at this checkpoint

1. An application can store fixed-length records in an unindexed
   file, reopen them in another process and scan physical slots in
   either direction. A slot number can identify a different record
   after reuse. Store an application ID from isam_unique_id() in
   the record for durable references between tables. Gaps are legal.
2. Creation persists index definitions in .dat. Open reconstructs
   them. Private B+ tree operations in isam_node.c support lookup,
   insertion, cascading splits, removal and root contraction on
   disk. Public insert maintains all unique indexes on files with
   no duplicate-enabled indexes. isam_record_find reads a complete
   row and its physical slot by a unique key. Applications
   must never update indexes themselves.
3. Use a separate file handle and cursors per worker in one open
   environment. A per-file latch covers .dat and .idx together for
   one operation. Two cursor calls do not share a snapshot. Close
   the writer before running the standalone read-only bcheck.
4. If a mutation fails after attempting a write, the writer gets
   the original error. Other operations on that active pair get EIO.
   Copy isam_last_error(env) immediately and stop the application.
   The flag disappears on last detach. Reopening is not recovery.
   A clean structural check cannot establish that a payload update
   completed. No rollback or recovery yet. See 0051m2 in TODO.md.

### First example (0051k8a)

Build and run from isam/ in a dedicated example directory.

    make hello bcheck
    mkdir -p demo-id
    .build/gcc/debug/hello demo-id
    .build/gcc/debug/bcheck demo-id/hello

[examples/hello.c](examples/hello.c) includes only isam.h and
standard headers. Start with greet() for the record operations.
Use open_files() to open the pair or build it from the static
greetings table. show() checks the
text terminator before printing. Store the full record size,
including unused bytes. The test reopens the file to check deletion.
Each run prints the application ID and physical slot with both greetings.
For example, two runs in a fresh directory print

    id=1 slot=1 Hello, world!
    id=1 slot=1 Hello, boa!
    id=17 slot=1 Hello, world!
    id=17 slot=1 Hello, boa!

C-ISAM 7.2 (6-5, 8-64) lets the application obtain a unique number
and store it in a key field. Here isam_unique_id writes row.id.
The slot returned by insert addresses the record for CRUD. Keep
the ID across updates. Use a unique primary index on id for keyed
deletion. The generator alone does not enforce uniqueness.
After deletion, reading the same slot must fail with ENOENT.
The slot may be reused. Deleted payload bytes can remain on disk.

As with C-ISAM isbuild and iswrite (8-16 to 8-17 and 8-68),
the application builds a file and writes a record directly.
Equal schema lengths specify a fixed record. The caller
passes the returned slot number explicitly to get, update and
delete. The file has no indexes and needs no cursor.

The program leaves hello.dat and hello.idx for inspection.
Run it again in the same directory. Like isopen (8-44), open
uses an existing file. If the data file is missing, try exclusive
creation. Never replace a surviving component. Check the record size
before CRUD. Size alone cannot identify an application schema.
The example reports the failing operation and exits on errors.
make check runs examples/hello_test.sh with a live row across runs,
checks the greetings and bcheck, and rejects incomplete pairs and
wrong-sized records without changing the existing bytes.

### Fixed stack tops (0051k7b)

See HI-IDX-006 and Fixed stack tops in DESIGN.md. The dictionary
occupies page 0. Page 1 holds reusable .dat slot numbers and page 2
holds reusable .idx page numbers. Dynamic pages start at 3.

1. An empty page stack top with a successor still has space to
   reuse. Allocation promotes the full successor and returns its
   former page. LISTED markers retain the next link and slot across
   both moves. Stack operations leave page 0 alone.
2. isam_test.c and isam_stack_test.c check bytes, LIFO order, reuse,
   reopen and I/O errors. A locally valid link can skip a group.
   The paired checker accounts for both chains and all trees to
   detect unreachable pages. bcheck_test.sh exercises the CLI.
3. **0051k7c.** check_page_boundary() in isam_mt_test.c seeds 511
   or 1022 free pages with both handles idle. A delete and insert
   move a page between stacks. Pause on retry after seven bytes of
   the page top, prove latch contention and check independent I/O.
   Fail a record peek before mutation and verify the next writer
   gets the expected slot. Check both stacks across reopen, drain
   in LIFO order and refill without growth. Run with make mtprobe.
4. **0051k7d.** See Allocator measurements below for paired release
   runs on one host. The one-worker case isolates repeated reuse.

### What motivated the change

In the 0051k6 Intel run, one worker made 3,249,473 pread calls and
2,124,488 pwrite calls for one million mixed CRUD attempts (seed 42).
The repeating two-insert, two-delete pattern repeatedly emptied and
recreated a record-list page. Fixed tops avoid this churn at the empty
boundary. Treat these counts as observations.

Throughput on one table stayed around 61,000 to 69,000 attempts per
second from 1 to 32 workers. In a separate four-table run with
10,000 rounds, 2,198 ID syncs dominated the time holding the ID
write latch. Wall times were 21.57 s with fsync, 22.33 s with
fdatasync and 4.52 s with sync disabled in the timed region.
The last run sacrificed durability. Keep fsync as the baseline.
See Worker profiles below for measurement scope and commands.

    make -s BUILD=release profile-scale MT_OPERATIONS=1000000 MT_SEED=42
    make -s BUILD=release profile MT_OPERATIONS=100000 MT_ROUNDS=10000 MT_SYNC=fsync

### Allocator measurements (0051k7d)

Compared 0051k6 (9c1a980f) and 0051k7c (1280c7bc) on the same
Linux guest, ext4, GCC 14.2 release, seed 42, no jitter. Run one
revision at a time with fresh fixtures. These times are local to
the guest. Only the old single-worker call counts were cross-checked
against the Intel run above.

    make -s BUILD=release .build/gcc/release/profile_stress
    .build/gcc/release/profile_stress 1 1000000 42 0 scale
    make -s BUILD=release profile MT_THREADS=8 MT_OPERATIONS=100000 \
        MT_ROUNDS=10000 MT_SEED=42 MT_SYNC=fsync

Repeat the last command with fdatasync and none. See Worker profiles
for the scope of each timer. The sync setting affects only mtmulti.

One worker, one million mixed attempts, no sync. Both runs reported
1,023 expected misses, 249,998 reused slots and 512 live records
in 514 slots. Both passed the paired check and reopen.

| Wrapped calls | 0051k6 | 0051k7c | Saved |
| --- | ---: | ---: | ---: |
| fstat | 2,374,995 | 1,999,996 | 374,999 |
| pread | 3,249,473 | 1,999,480 | 1,249,993 |
| pwrite | 2,124,488 | 1,499,491 | 624,997 |
| Total | 7,748,956 | 5,498,967 | 2,249,989 |

The 29.0% reduction includes skipping dictionary reads during
ordinary record stack access. Emptying the stack no longer returns
its top to the page allocator. Counts measure calls, not physical
disk transfers. The 8 KiB reservation is per file pair.

Repeating in reverse order reproduced the exact counts. Mean
INSERT and DELETE latch hold times below are in microseconds.

| Revision | Order | Wall seconds | INSERT | DELETE |
| --- | --- | ---: | ---: | ---: |
| 0051k6 | first | 12.760 | 25.465 | 18.441 |
| 0051k7c | second | 6.368 | 11.647 | 7.707 |
| 0051k7c | first on repeat | 7.193 | 12.781 | 8.509 |
| 0051k6 | second on repeat | 12.607 | 24.785 | 18.459 |

Eight workers on one table, three runs of 100,000 attempts per
revision. Wall times ranged from 1.35 to 2.16 s before and 0.84
to 1.44 s after. Scheduling changes the number of hits and reused
slots even with the same seed. Avoid a fixed speedup claim.

Four tables, eight workers, 10,000 rounds, one run per setting.
All ID and reopen checks passed. Wait is mean write latch acquisition
time in microseconds. Hold is mean time under the UNIQUE_ID latch,
including synchronization. Each cell lists 0051k6 then 0051k7c.

| Mode | Wall seconds | Wait us | Hold us |
| --- | ---: | ---: | ---: |
| fsync | 11.878 / 7.903 | 74.1 / 52.5 | 3340 / 2706 |
| fdatasync | 9.064 / 5.867 | 59.3 / 39.2 | 1296 / 1038 |
| none | 6.310 / 4.175 | 38.4 / 24.6 | 4.3 / 3.5 |

These runs predate 0051k9 and made 2,198 ID sync requests. The none control skips
them and loses durability. Keep fsync as the baseline. See ID
block reservation below. These runs do not measure
transaction commits or justify changing the sync policy.

### ID block reservation (0051k9)

Seven alternating runs per build on the same host, GCC debug,
profile_multi 1000 42 0, eight workers and real fsync. Medians in
milliseconds. Hold includes sync. Wait sums write lock acquisition
time across workers. Neither is additive with wall time.

| Revision | IDs | Syncs | Wall | ID hold | Sync | Write wait |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0052h | 224 | 224 | 540.426 | 378.222 | 376.883 | 1454.775 |
| 0051k9 | 224 | 14 | 317.847 | 29.570 | 29.501 | 856.305 |

The three busiest files issue 64 IDs each, the fourth 32. Verification
after last close runs outside the timer. Timing depends on storage
and scheduling. Only the call counts are test requirements.

### After the allocator

1. **0052.** Finish single-table indexed access first. Test indexed
   traversal, delete and update, then concurrent CRUD. Keep
   the primary stable. Extend hello once all its calls work.
2. **0053.** Try users and comments with the public API before WAL.
   Preserve physical scans. Test a batch of
   comments ordered by (user_id, comment_id). Seek strictly past
   the last pair even if it has been deleted. Stop when user_id
   changes. Close the cursor before sending the batch to a client.
   Verify keys against records both ways. Keep HI-IDX-005 as a
   release gate. 0051m2 depends on the rollback design. A failed
   partial change must not become visible through another handle.
3. **ISAM-05 and ISAM-06.** Qualify multi-file transactions,
   recovery and backup before Beep migration. Compare committed
   results against an independent model. Keep application rules,
   authorization and schema migration in Beep.

### Decisions still open

- For 0052, settle key length for text, binary and partial keys,
  indexed start positions, duplicate traversal and transaction
  lock ownership. A cursor must not release protection still needed
  by its transaction. See HI-API-001 for handle ownership.
- The 0051h baseline uses transaction-owned file locks on demand.
  Keep ordinary reads protected by default and dirty reads explicit.
  Measure contention before choosing finer locks. Distinguish
  physical page access from logical protection across calls.
- The WAL plan uses one ordered log per environment with private
  preparation and multiple active writers. Decide standalone write
  semantics and durable undo ordering before implementation. See
  Transactions and checkpoints in DESIGN.md. Restore authoritative
  data first. Limit rebuild to affected files only if the set is
  provably complete.
- Schedule variable records separately. Keep keys in the fixed
  prefix and payload tails in a future .var component under the
  same file ownership. Rebuilding .idx must never lose user bytes.
  See HI-VAR-001 through 007. Offline rebuild, utilization reporting
  and optional scrubbing also remain on the backlog.

## Purpose

Build a small, linkable GNU C17 library for indexed record access.
An application supplies opaque record bytes, lengths and key
definitions. The goal is integrated storage, indexing and transactions.
No SQL, database daemon or external database dependency is required.

Develop and test the library independently of Beep. The first
intended consumer is beepdbd. Keep integration with Meta and
meta_process in the application. Preserve Beep contracts and data.

The functional reference is IBM's C-ISAM 7.2 Programmer's Manual.
We want its simplicity and useful behavior, not a drop-in clone
or its historical disk format. API, ABI and disk compatibility with
C-ISAM are not promised.

## Current state

| Component | Implemented behavior |
| --------- | ----------------------------------- |
| Build | Standalone GNU Make, GCC/Clang debug/release selection |
| Public API | Opaque ADTs, status_t, errno, I/O details per thread and environment |
| Environment | Shared read-only or exclusive read/write, close and free |
| Schema | Length range, optional primary + 63 secondary slots, 16 individually ordered parts per index |
| Index definitions | Unique/duplicates, bytes/signed/unsigned parts, DEF-1 codec |
| Key extraction | Private isam_key.h, raw parts in definition order |
| Key part comparison | Bytes and signed or unsigned integers in either byte order |
| Composite comparison | Full extracted keys in mixed directions and byte orders |
| Text comparison | Private callback, two byte lengths, context and error propagation |
| Byte I/O | Replaceable io_ops, POSIX backend, exact transfers |
| Data header | 128-byte HISAMDAT v3, 32768-byte prefix, older versions rejected |
| Index dictionary | 4096-byte HISAMIDX v3, 64 root slots, geometry and reference bounds |
| Index allocator | Private chained free-page list, 510 IDs per block |
| Free record IDs | LIFO stack in .idx shared by delete and insert |
| Data file | Exclusive build, open/close, geometry validation |
| Insert | Reuse before append, return uint64_t record ID |
| Get | Retrieve fixed-length records by ID, validating geometry and state |
| Find | Exact unique key in a record buffer, no cursor movement |
| Update | Replace a live fixed-length payload in place |
| Delete | Mark deleted, push ID |
| Check | Read-only paired bcheck with record and page bitsets |
| Paths | Nested names, asprintf(), POSIX path resolution |

Create persists complete definitions in .dat. Open reconstructs the
schema. Borrow it with isam_file_get_schema() until the file becomes
closed. Inspect IDs 1 through 64 and skip unused slots. Both checkers
validate DEF-1. Indexed insert supports unique keys up to 240 bytes.
Indexed deletion by slot and mutations on duplicate indexes
return ENOTSUP. Zero-length and
variable-length records remain unsupported. Transactions remain
ENOSYS stubs. isam_check(env, path) checks one physical
data file. Run bcheck
with the base name to verify both files, including free lists and
tree structure, live key bytes and leaf counts.
Exclude writers during either check. No automatic repair.

Slot allocation has no persistent counter. A slot is
one state byte followed by the payload. Deleted bytes remain readable
in the raw file until overwritten. The paired checker reads live key fields.
Record IDs start at 1. Deleted slots are reused via the disk-backed
list in .idx. A failed mutation can desynchronize the pair.
The append boundary is the file size. A failed insert may leave a
partial slot; later open or append rejects inconsistent geometry.
No atomic transaction, crash recovery, backup
or power-loss durability guarantee exists in this prototype.

Application IDs are independent of physical slots. Recreate scratch
files for DAT-HEADER-3. Counter changes hold the write latch
through data file sync. No per-record field is added automatically.
See HI-UNIQUE-001.

## Inspecting failures

Read errno on failure. Call isam_last_error(env) on the same
thread before its next fallible call on that environment. NULL
means no I/O details. Copy cause (original errno), operation,
component and offset before thread exit or environment destruction.
An offset of -1 means no byte position applies. Inspection preserves
errno. See DESIGN.md 0051k4 and HI-ERR-001.

## Working with a file pair

Open the common database directory with isam_env_open() for
exclusive access or isam_env_open_readonly() for shared reads.
Query the mode with isam_env_is_readonly(). A conflict returns
EBUSY immediately. Close and reopen to change mode. Creation,
record mutations and ID changes return EROFS on a reader.

Use cooperating programs, stable paths and a local filesystem.
The directory lock covers its root for the entire open interval.
Active pairs also lock both components against conflicting aliases.
Do not treat overlapping roots as separate copies. No recursive
lock protects files reached through other roots between opens.
The bcheck CLI requests shared ownership of the containing directory
and both files. Close the writer before running it on that directory.

For a logical file named users in environment /srv/db, pass users
to isam_file_build and isam_file_open. Both /srv/db/users.dat and
/srv/db/users.idx must be present at open. A lone data file from
an earlier prototype needs explicit migration or recreation.

    .build/gcc/debug/bcheck /srv/db/users

The CLI checks both components. isam_check(env, "/srv/db/users.dat")
checks only the data file. Neither proves that a compatible pair
comes from the same backup. Exclude writers and retain both files.
A clean check cannot prove that a live payload survived a failed
update. There is no repair or recovery tool yet.

The checker accounts for every index page after page zero exactly
once, as allocation metadata or a tree node. Extend that traversal
and its corruption tests with each new persistent page kind.

## First milestone (complete)

Store an ordinary C struct, close the file and environment, exit,
start another process and read the original bytes by record ID.

- 0024: isam_record_get() implemented and tested.
- 0025: Independent writer/reader process persistence verified.

The writer closes all ISAM resources and exits; waitpid() confirms
its exit before the reader starts with exec. Since 0030e, the writer
inserts two structs and deletes ID 2. The reader reuses ID 2 before
checking both payloads. ID 1 demonstrates persistence across process
exit. ID 2 demonstrates persistent free space and reuse.

Review TODO.md before implementing indexes or transactions.

The manual extraction work (ISAM-01 and ISAM-02) remains open.
Complete the relevant extraction, review and acceptance-test
specification before implementing each new feature. Follow the
manual-first workflow in AGENTS.md.

## Requirements and direction

The following are goals. Check Current state above for availability.

- Fixed- and variable-length records, CRUD, reusable free space.
  Distinguish slot identity from permanent application identity.
- Persistent B+ trees with bounded working memory, multiple
  indexes, an optional primary key, unique and duplicate keys, composite
  keys, range searches and bidirectional cursors.
- Text sorting with a configurable comparison callback and a
  persistent collation identity/version; no persisted addresses.
- Multiple read-only environments or one writable environment can
  own an area. Multiple areas may coexist. Transactions acquire
  shared or exclusive locks per logical file on demand. Writers
  on disjoint files can proceed concurrently. Conflicts return
  EAGAIN and require rollback of the explicit transaction.
- Ordinary reads need no explicit transaction. Protect reads by
  default. Separate dirty reads can be mixed with protected reads
  in one transaction. See DESIGN.md 0051h and HI-CON-001 to 007.
- Explicit transactions spanning multiple ISAM files in one
  environment, atomic index maintenance, commit, rollback, recovery,
  checkpoints, backup and restore.
- Recover authoritative data first. Plan for a full rebuild
  after an unclean stop unless the affected set is known. Replication
  is separate future work.
- Online backup and read-only bcheck use consistent snapshots.
  Separate repair and rebuild may exclude access to affected files.
  Keep import/export and administration utilities separate.
- Full-text search and media deduplication/perceptual matching
  are application-level concerns, outside the ISAM library.
  Beep plans to store text posts and comments as variable-length
  records, and images and videos as external files with database
  references. Coordinate their consistency, backup and recovery
  at the application level. No dedicated large-object engine.

## Architectural boundaries

- File/record/tree operations use byte I/O callbacks and do not
  need to know about WAL or transactions. Byte I/O does not decide
  locking, transaction ordering or retry policy.
- Backend-local fd is int, offsets off_t, sizes/counts size_t.
  Persistent identities and metadata use explicit fixed widths.
  ISAM metadata is little-endian; application bytes are opaque.
- Supply a base name to build and open. Both .dat and .idx are
  required. Variable-length records remain a requirement. The
  future .var component will hold variable data. See DESIGN.md
  (0051j8) for decisions and candidate layout, and REQUIREMENTS.md
  (HI-VAR-001 through HI-VAR-007) for the pending acceptance tests.
- The owner handles live administration. Standalone tools can own
  an offline environment or inspect a consistent copy. The application
  handles authorization, deployment and schema migration. Beep is a
  test consumer. The library has no server or RPC dependency.

## Manual and documentation

See [reference material](doc/README.md) for the X/Open editions
and the [1985 interface inventory](doc/XOPEN-ISAM.md).

Keep three types of information distinct:

- CISAM-7.2-FORMAT.md: original layouts, printed page citations,
  byte widths, offsets, constraints and unknowns.
- REQUIREMENTS.md: observable rules, source, adoption decision and
  acceptance tests. Keep Highlander-specific requirements distinct.
- DESIGN.md: Highlander's chosen contracts, formats and deviations.

The chapter 2 review (0037) covers CIS72-IDX-001 through 019 in
[REQUIREMENTS.md](REQUIREMENTS.md) and CIS72-BTREE-NODE in
[CISAM-7.2-FORMAT.md](CISAM-7.2-FORMAT.md). See the open choices
in [DESIGN.md](DESIGN.md). The 0038 review covers key types and
localized order (chapter 3 and Appendix B). See the B+ index plan
in [TODO.md](TODO.md). See DEF-1 in DESIGN.md and HI-DEF-002 in
REQUIREMENTS.md. Extraction remains incremental.
Cite the October 2001 edition, part number 000-7897B, and printed page
numbers. The repository manual is isam-7.2.pdf. Appendix D is the
priority for disk structures. Do not treat hypotheses about design
rationale as source facts or infer verified behavior from TODO.md.
Use the accepted requirements as the scope boundary.

## Development and handoff

Do not implement anything that cannot be tested. Test first,
implement the smallest change, run and inspect the tests. Use
assertions for caller bugs, normal failures for external input
and I/O, and release-active test checks.

From isam/, use make check for a quick GCC debug run. For patch
verification use make toolcheck. It runs debug, release and combined
ASan/UBSan tests for one toolchain (GCC by default). Use make
toolcheck TOOLCHAIN=clang for Clang alone. The optional make
fullcheck runs both toolchains and stops on failure. Run make
valgrind separately when needed.

Routine checks are quiet on success (0051k7b3). Each test command
runs separately. On failure make shows the case, build and captured
stdout. Stderr stays visible. Use make -k check to continue with
independent cases, or make -k fullcheck for the whole matrix. Both
return failure if a test fails. Direct stress and profile targets
retain their reports. GNU Make 4.4 supports parallel compilation
with ordered test execution. Older versions may serialize builds.

The regular suite runs isam_error_test for independent worker
diagnostics, short transfers and failure during cleanup.

The regular suite runs isam_handles_test for concurrent open and
close, alias matching, pending references, shared readers, exec,
owner death and cleanup failures. The CLI test uses util-linux flock.

The regular suite runs isam_mt_test. Use make mtprobe to run it
alone. Expect success. Two workers contend at the pair latch during
allocation, a partial append and a short write. Readers can overlap.
A different file must progress while a writer is paused.
0051j2 forces contention during record stack page publication and
release. It runs in the same test, including offline checks and
reopen after each fill and drain.
0051j3 runs two physical cursor readers, a writer and two ID
issuers on each of six fixed record sizes in the same test.
Check the next ID and every live slot after reopening.

make check includes a 512-call smoke run. Use make mtstress for
8 workers, 20000 total calls and seed 42. For a longer run use
`make mtstress BUILD=release MT_OPERATIONS=1000000`. Override
`MT_THREADS` and `MT_SEED` to change worker count and seed.
The ranges are 1 to 64 threads, 8 calls per thread minimum to
10000000 total calls, and an unsigned 32-bit decimal seed. A
600-second alarm bounds hangs. Large runs can consume substantial
space for logs and temporary data under the working directory. See
DESIGN.md 0051j1 for the model and limits on reproducibility.
The CRUD counts include all attempts. expected_enoent counts GET,
UPDATE and DELETE calls that correctly found a deleted slot. Replay
checks each result. After reopen, live plus free must equal slots.
Reused slots count once per successful reuse, including repeats.

make check runs the controlled four-table schedule and eight rounds
of mixed work. Use make mtmulti for 1000 rounds or override MT_ROUNDS
(4 to 1000000). For example, use
`make mtmulti BUILD=release MT_ROUNDS=20000`. Each round includes
14 temporary records across six writers plus a scan and a reopen.
The watchdog reports worker, table and operation on a stall.
See DESIGN.md 0051j4 for the ID checks and progress criteria.

Timing jitter is off by default. Use `make mtstress MT_JITTER=1`
or `make mtmulti MT_JITTER=1 MT_SEED=42`. The same settings apply
to the mixed smoke runs in make check. MT_JITTER accepts 0 or 1.
The seed defaults to 42. The jitter line reports yields/sleeps
before worker operations (calls) and inside read/write callbacks
(io). A seed repeats delay decisions for a given stream of calls.
It does not fix the thread schedule. See DESIGN.md 0051j6.

The check target requires a linker supporting GNU ld --wrap.
isam_wrap_test injects allocation and POSIX failures. isam_mt_test
observes latch acquisition and injects lock errors. isam_mt_stress
records order at unlock. isam_mt_multi observes both kinds of
latch contention. No test hooks are compiled into libisam.

Run make coverage separately with GCC, matching gcov and awk. Each
run replaces .build/gcc/coverage/ and runs check with -O0 and NDEBUG.
See summary.txt there for production C files and *.gcov for annotated
sources, including headers. Lines marked ##### were never executed.
Function coverage counts functions called, branch coverage counts
outcomes taken. A dash means no applicable sites. Missing counter
data is expected for unlinked objects such as the isam_tx.c stubs.
See [COVERAGE.md](COVERAGE.md) for the 0051f results and earlier reviews.

Each run includes the C suites and bcheck_test.sh. Individual
targets remain available, including make check BUILD=release,
make sanitize and make valgrind. To rerun the stack tests after
the build, run .build/gcc/debug/isam_stack_test. A failed stack
test prints the fixture path and retains it for review.

ASan and UBSan use .build/$(TOOLCHAIN)/sanitize and stop on errors.
Leak detection follows the runtime default. On hosts where ptrace
prevents LeakSanitizer from running, use ASAN_OPTIONS=detect_leaks=0
for that invocation only. Valgrind uses the ordinary debug build,
follows exec and reports memory errors with exit status 99 so they
cannot satisfy expected bcheck errors. Run these targets separately
from other jobs building the same configuration.

### Worker profiles (0051k5, 0051k6)

    make -s BUILD=release profile MT_SYNC=fsync
    make -s BUILD=release profile MT_SYNC=fdatasync
    make -s BUILD=release profile MT_SYNC=none
    make -s BUILD=release profile-scale MT_OPERATIONS=100000

Run separately on the same filesystem and rotate the order on repeats.
Both executables use the normal archive and disable jitter. mtstress
uses MT_THREADS (8), MT_OPERATIONS (20000) and MT_SEED (42). It never
syncs. mtmulti uses eight workers, four tables and MT_ROUNDS (1000).
Only the latter issues IDs, once per writer route entry every
64 rounds starting with the first. Sync once per block of up to 16
IDs per file. MT_SYNC defaults to fsync. The
none control is deliberately non-durable and counts skipped requests.
The four verification IDs outside the timer always use real fsync.
Neither workload measures WAL, checkpointing or durable CRUD.

profile-scale runs only mixed CRUD at 1, 2, 4, 8, 16 and 32 workers.
Use a multiple of 32 from 256 through 10000000. Each worker rotates
through all roles. Each run checks equal counts of the four operations.
The target range, successful operations and reuse depend on scheduling.
Use CRUD attempts per wall second for comparisons within this series.
The usual profile target retains the original roles for comparison
with mtstress and mtmulti at MT_JITTER=0. Timers perturb scheduling.

Wall time spans the first start to the last finish after the barrier.
Worker percentages use summed elapsed worker time, including scheduling
delays. The first table includes pthread latch acquisition, including
direct opens, and worker I/O. Other includes unlock and bookkeeping.
Setup, controlled probes, replay and verification are outside the timer.

The second table counts individual latch holds by operation. CURSOR
counts each combined read, including the EOF probe. OPEN counts
validation under the latch.
Nested I/O including sync also appears in the first table. Never add
the tables together. Compare absolute times as well as percentages.
Percentiles are upper bounds from power-of-two nanosecond buckets
capped at the observed maximum. With few samples p99.9 can be the max.
Use make check for correctness only.

### Performance baseline (0035)

See [PERFORMANCE.md](PERFORMANCE.md) for the 100,000-slot run on 0035.
Defer tuning until B+ indexes and transactions are implemented.

    make -s benchmark
    make -s benchmark BENCH_RECORDS=100000 TOOLCHAIN=clang

Use a positive multiple of 100 below UINT32_MAX. The default runs
10,000 slots per size (64, 256, 1024, 4096 bytes). A private directory
in the current filesystem holds one file pair at a time. Allow about
42 MB at the default size. Ordinary exit cleans up the directory.

The standalone program links the normal release archive. One thread,
buffered I/O, no explicit sync or cache eviction. The same data is
reused across phases. Do not interpret this as durable throughput.
Record the commit, compiler, CPU, filesystem and load when comparing
runs. Repeat on the same host. Run external profilers separately.

- Append consecutive IDs, get in order, then sample with replacement
  from a fixed seed. Update all, delete all and reinsert in LIFO order.
- Run the release bcheck executable on the refilled pair, including
  startup and exit. File lengths are logical bytes, not allocated blocks.
- Scan both ways with 0, 25, 50 and 90 percent deleted. Rank slots
  within each hundred by multiplying their zero-based position by
  37 modulo 100. Delete ranks below the threshold outside the timer.
- holes% is the starting fraction deleted. Count is the number of
  operations (live records for scans, slots for bcheck). MiB/s is
  logical payload per second, not measured disk traffic. CLOCK_MONOTONIC
  brackets each batch including loop and validation overhead.

Smoke test: make -s benchmark BENCH_RECORDS=100 should report 60
timed rows and four successful bchecks. Each direction must return
100, 75, 50 and 10 live records. Invalid counts must fail.

Use small numbered git-apply patches, not autonomous commits.
Assume the caller is in isam/. Give the test command in a shell
group piped through "|& tee x" without copying the log, and a
separate commit command with the patch number. The maintainer
reviews, applies, tests, commits and pushes.

At a session change, read the latest repository files and verify
the baseline before preparing the next patch. Use TODO.md to
select a single task; update its evidence and these documents
only when decisions or actual progress change.

[manual]: https://publib.boulder.ibm.com/epubs/pdf/7897b.pdf
