# Highlander ISAM

Working name: isam. Module: highlander/isam.
Status: standalone prototype through 0043d (read-only schema discovery).
0051k2 allows shared readers or one exclusive read/write owner
per database directory on local Linux. See HI-ENV-001.
0044b specifies fixed-width B+ tree nodes.
0044c implements the BTREE-1 codec in memory.
0045 adds single-leaf operations and an
independent model. 0046 checks separator order and routes within
one internal node. 0047 adds private read-only tree lookup with
a caller-supplied root. 0048 inserts into existing non-full leaves.
0049a and 0049b split leaves and internal nodes in memory.
0049c propagates splits one level at a time into caller buffers.
0049d1 validates a stable tree with a caller-supplied root and
shared page ownership set. 0049d2 stores roots in IDX-DICT-2 and
checks all trees and both lists together. Recreate old scratch
files. 0049e inserts into one persisted tree, including the first
leaf, parent updates and root growth. Keep access exclusive.
0049f checks both trees against independent sorted arrays across
reopen and injects faults throughout cascading splits. 0050a keeps
the original leaf full on append. 0050b propagates the leaf decision
through full ancestors. 0050c skips writes of the original leaf
and full ancestors on sequential splits.
0051a lowers bounds and removes children in one in-memory branch.
0051b removes a pair from a persisted tree when the leaf survives.
0051c detaches empty leaves and childless branches before page reuse.
0051d contracts or removes the persistent root and reuses pages.
0051e compares mixed mutations with live slots across reopen.
0051f checks retained child links and exercises deletion I/O failures.
0051g leaves deleted .dat payloads intact until reuse.
0051h specifies transaction-owned file locks and separate dirty
reads. Documentation only. Transaction calls still return ENOSYS.
0051i through 0051l cover worker handles and per-call synchronization.
Use one stable environment and separate handles and cursors per worker.
Open, CRUD, physical cursor calls and IDs share a latch per file pair.
Keep creation, offline checks, path changes and teardown exclusive.
Separate instances now coordinate via flock, including across
processes. Shared failure handling and qualification remain pending.
See DESIGN.md and HI-MT-001 to 004.
0051j9 records environment ownership, failure lifetime and thread-local
diagnostics (HI-ENV-001 to 003 and HI-ERR-001). It assigns CRC16 to
future .var block headers (HI-VAR-006 and 007). Design only.
0051k3 and 0051k4 implement isam_last_error(env) and HI-ERR-001.
0051k5 adds make profile for MT workers. See Worker profiles below.
0051k6 measures latch holds, percentile bounds and mixed CRUD
scaling. Compare ID sync modes only in the profile program.
0051k7a specifies fixed stack tops (HI-IDX-006). See DESIGN.md,
Fixed stack tops. The format change and bcheck updates are pending
0051k7b. Current files still use IDX-DICT-2.
The shared WAL and checkpoint plan is design only. 0051m is
deferred pending rollback design. See DESIGN.md, Transactions
and checkpoints.
HI-IDX-004 requires automatic index maintenance at CRUD integration.
0042r2 records duplicate and seek rules, index erasure and logical IDs.
HI-KEY-008 is accepted. Public indexed cursors remain unimplemented.
Documentation checkpoint 0031 covers the 0030f baseline.
Fixed-length CRUD, slot reuse and paired bcheck are implemented.
Physical cursors (selector 0) support both directions and live slot reuse.
See REQUIREMENTS.md, CIS72-ID-001 and CIS72-CUR-001 through 005.

Read this file, [AGENTS.md](AGENTS.md), [TODO.md](TODO.md) and the
relevant sections of [DESIGN.md](DESIGN.md) before making changes.
The committed source and tests are authoritative for what works.
Do not restart the project or redesign the API on session changes.

## Purpose

Build a small, linkable GNU C17 library for indexed record access.
An application supplies opaque record bytes, lengths and key
definitions. ISAM handles storage, indexing and transactions.
No SQL, database daemon or external database dependency is required.

Develop and test the library independently of Beep. The first
intended consumer is beepdbd. Eventually integrate with Meta and
meta_process, preserving Beep's application contracts and data.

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
| Index dictionary | 4096-byte HISAMIDX v2, 64 root slots, geometry and reference bounds |
| Index allocator | Private chained free-page list, 510 IDs per block |
| Free record IDs | LIFO stack in .idx shared by delete and insert |
| Data file | Exclusive creation, open/close, geometry validation |
| Insert | Reuse before append, return uint64_t record ID |
| Get | Retrieve fixed-length records by ID, validating geometry and state |
| Update | Replace a live fixed-length payload in place |
| Delete | Mark deleted, push ID |
| Check | Read-only paired bcheck with record and page bitsets |
| Paths | Nested names, asprintf(), POSIX path resolution |

Create persists complete definitions in .dat. Open reconstructs the
schema. Borrow it with isam_file_get_schema() until the file becomes
closed. Inspect IDs 1 through 64 and skip unused slots. Both checkers
validate DEF-1. Until B+ trees are implemented,
indexed files reject record mutations with ENOTSUP. Zero-length and
variable-length records remain unsupported. Transactions and cursor
searches remain ENOSYS stubs. isam_check(env, path) checks one physical
data file. Run bcheck
with the base name to verify both files, including free lists and
tree structure. Checking keys against records follows in 0053.
Exclude writers during either check. No automatic repair.

Slot allocation has no persistent counter. A slot is
one state byte followed by the payload. Deleted bytes remain readable
in the raw file until overwritten. Both checkers skip slot payloads.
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
to isam_file_create and isam_file_open. Both /srv/db/users.dat and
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
- Recover authoritative data first. Initially rebuild all indexes
  after an unclean stop. Replication is separate future work.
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
- Supply a base name to create and open. Both .dat and .idx are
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
verification use make toolcheck. It runs debug, release, ASan with
UBSan and Valgrind for one toolchain (GCC by default). Use make
toolcheck TOOLCHAIN=clang for Clang alone. The optional make
fullcheck runs both toolchains and stops on failure.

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

    make -s -j8 BUILD=release profile MT_SYNC=fsync
    make -s BUILD=release profile MT_SYNC=fdatasync
    make -s BUILD=release profile MT_SYNC=none
    make -s BUILD=release profile-scale MT_OPERATIONS=100000

Run separately on the same filesystem and rotate the order on repeats.
Both executables use the normal archive and disable jitter. mtstress
uses MT_THREADS (8), MT_OPERATIONS (20000) and MT_SEED (42). It never
syncs. mtmulti uses eight workers, four tables and MT_ROUNDS (1000).
Only the latter measures ID sync, once per writer route entry every
64 rounds starting with the first. MT_SYNC defaults to fsync. The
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
includes both moves and gets, OPEN covers validation under the latch.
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
