# Highlander ISAM Design

This file records Highlander-specific decisions. C-ISAM behavior belongs
in `REQUIREMENTS.md`; original C-ISAM disk layouts belong in
`CISAM-7.2-FORMAT.md`.

## ISAM-03: Manual-first design and scope (0029b)

**Decision:** Use the C-ISAM 7.2 Programmer's Manual as the
functional and algorithmic starting point. Follow the six-step
workflow in AGENTS.md. Justify departures rather than similarities.
The historical API, ABI and file format are not compatibility goals.

**Reason:** Prefer proven simple algorithms when they meet the
requirements. Modern field widths, resource lifetimes, callbacks
and concurrency contracts may justify a different implementation.
Do not introduce optimization or features without a demonstrated
requirement. Keep source facts separate from hypotheses and accepted
Highlander decisions.

### Free-space allocation

0030a through 0030f implement the reviewed fixed-slot policy.
See IDX-DICT-3, IDX-FREE-2 and IDX-RECORD-2 for current allocation
rules. Earlier descriptions of movable heads, append-only insertion
and single-file operation are historical.
Slot state determines liveness. The persistent record list must
agree with it. Concurrency and recovery remain open. The original
D-6 free-list encoding remains ambiguous.

### Variable-length records and media

Variable-length records are a core requirement. Beep needs them
for text posts and comments. Large image and video files are planned
to live outside ISAM; database records may hold references and other
metadata. Content-addressing, deduplication, perceptual hashing and
the consistency of external media with transactions and backup are
application-level concerns. ISAM does not need a dedicated media
or large-object engine.

#### Variable storage decisions (0051j8)

CIS72-DAT-VAR and CIS72-REMAINDER separate the valid length from
allocated space. A fixed stride likely made direct record access
cheap while slotted pages let several short tails share space.
We want direct access and reuse. Beep also needs to recover text
after loss of .idx (CIS72-VAR-001). Keep the 0043a decision to
store authoritative data in .dat and .var. Rebuilding .idx must
require neither an old index nor any metadata held only there.

A record has a fixed prefix of min_len bytes and one opaque tail.
max_len bounds the entire record. Applications encode any fields
inside the tail. Only the prefix can contribute key parts. Use
explicit lengths per call so workers share no current length.
Fixed files keep their current two components and slot layout.

In a variable file add one absolute byte offset per .dat slot to
the .var block header. Zero means no tail and costs no block.
Keep length and size class in the block. This costs a header read
to discover length but avoids two copies of mutable metadata.
One allocation bit selects the meaning of the same eight bytes.
A live block names its physical record ID. A free block links to
the next free block of its class. There is no separate .var index.

#### Candidate encoding and allocation for review

Use little-endian fields and an eight-byte .dat offset. Reserve
4096 bytes at the start of .var, including 256 eight-byte free
list heads (2048 bytes). Zero ends each list. Each block starts
with this proposed 16-byte header, followed by its full capacity.

| Offset | Bytes | Allocated | Free |
| ------ | ----- | --------- | ---- |
| 0 | 8 | Nonzero physical record ID | Next block offset or zero |
| 8 | 4 | Valid tail length from 1 through capacity | Zero |
| 12 | 1 | Class 0 through 255 | Same class |
| 13 | 1 | Flags 0x01 | Flags 0x00 |
| 14 | 2 | CRC16 of bytes 0..13 | CRC16 of bytes 0..13 |

0051j9 assigns the two reserved bytes to a little-endian CRC16
over the serialized header fields. Check it before using the class
to step to the next block or trusting a length or free link. A
length bit flip can expose old bytes while still fitting capacity.
Cover both live and free headers. Reject unknown flag bits and
inconsistent fields even with a valid CRC. Only the allocation bit
selects the interpretation. Still check membership and extents.

The CRC detects accidental header damage. It cannot verify payloads,
identify a stale but valid header or establish commit. No checksum
is added elsewhere. Agree on the CRC parameters and independent
test vectors before implementing the codec.

For class c = 16g + i, with g and i each in 0..15, try capacities
in bytes of 8(i+1) for g = 0 and (17+i) times 8 times 2^(g-1)
otherwise. Classes 0, 15, 16, 31, 32 and 255 hold 8, 128, 136,
256, 272 and 4194304 bytes respectively. This gives finer steps
than powers of two. The proposed 4 MiB limit applies to the tail.
Check schema bounds, offset conversion and extent arithmetic
before writing. Both the header and capacity are multiples of 8.

Choose the smallest fitting class for a new tail. Pop its head
or append a complete extent at EOF. Push freed blocks onto their
own lists. No splitting, coalescing or continuation chains. Space
in another class can remain unused. Retain the block on nonempty
shrink or growth within capacity. Expose only valid bytes. Ignore
free payloads as for deleted data in 0051g. Clear the reference
and release the block on emptying the tail or deleting the record.

For growth beyond capacity, write a replacement, redirect the
slot, then release the old block. This sequence is not atomic.
For example, record 17 with 734 tail bytes in class 54 at offset
4096 needs class 55 for 737 bytes. With no other blocks, the new
header starts at 4848. Failure just before or after redirection
can leave two allocated blocks naming 17. The slot identifies the
referenced one. Neither owner ID nor file position proves commit.

#### Checking and concurrency

Walk .var from the header to exact EOF by class extent. Check
all links against discovered block starts. Alignment and bounds
alone admit forged headers inside payloads. Require a one-to-one
match between live nonempty tails and allocated blocks, including
the reverse owner check. Visit every free block exactly once on
its own class list. Report corruption without repairing it. Stop
if the next boundary cannot be established safely. Reused physical
IDs cannot distinguish every stale reference to the same owner.

Extend the shared logical file, its operation latch and HI-IDX-005
failure state to cover .var. Hold the same latch through allocation,
slot changes and release. Reject missing required components on
ordinary open. Offline index rebuild is a separate operation.
0051m2 is deferred until the rollback boundary is defined. Publish
failure before releasing the latch, including when a later read
fails after a write. Reopen must not bypass the failure state.
This provides no crash recovery or transaction rollback by itself.

**Status:** Design only. See HI-VAR-001 through HI-VAR-007 for
planned tests. Review the class schedule, shrink policy, limits,
exact file headers, component matching, versioning and slot offsets
before coding. No change to disk bytes or supported schemas here.

## ISAM-03: Fixed-width integer types

**Decision:** Use explicit fixed-width integers for persistent metadata
and identifiers. Use size_t for runtime buffer lengths, sizes, array
subscripts and counts; off_t for runtime byte offsets; int for file
descriptors. Require at least 64-bit off_t and eight-bit bytes. Do not
rely on compiler padding or native structure layout for ISAM metadata.

**Reason:** The modern Highlander version needs explicit, portable integer
representations. C-ISAM's field widths remain source facts and do not by
themselves determine Highlander's API or disk format.

**Status:** Implemented for the current file format and byte I/O.
Future persistent structures must have their own explicit layout,
conversion checks and compatibility decisions.

## ISAM-03: Abstract data types

**Decision:** Design the library around abstract data types with explicit
operations and invariants. Keep representation details private behind
their interfaces, and make ownership and lifetime rules explicit.

**Reason:** Encapsulation lets each component maintain its invariants and
be tested through its supported operations. It also keeps callers from
depending on in-memory representations that may change.

**Status:** Schema, environment and file lifecycle are implemented.
Use one named struct per type, with opaque public declarations.
The primary ADT argument is p. Allocating constructors return a
pointer or NULL; free is void. Open and close manage resources
independently of allocation. Transactions and cursor searches are still stubs.

## ISAM-03: Testing depth

**Decision:** Apply very thorough testing throughout development. Each
observable requirement and internal invariant should have focused tests.
Exercise boundary cases, invalid and corrupt input, resource failures,
short I/O, and recovery paths where applicable. Use deterministic fault
injection for storage and transaction failure points.

**Reason:** Correctness includes behavior under failure and across
reopen/recovery, not only successful calls in a single process.

**Coverage (0050d):** Aim to exercise every implemented function and
every reachable line and branch. Review and explain gaps. Keep stubs
visible. Do not violate preconditions or change production code to
raise a score. There is no percentage gate.

Measure an unoptimized GCC build with NDEBUG so assertion failures
are outside the branch count. Retain debug tests separately. Report
production C files, including bcheck. Keep header annotations separate
because gcov can emit several copies of one inline function. Count a
branch only if taken, even when its condition was evaluated. Coverage
does not establish that the tests checked the right results.

Check that repeated runs start fresh, a failed test stops reporting,
unlinked objects remain visible and test sources are absent. Compare
the summary with gcov counts and inspect the annotated sources.

## ISAM-03: Correctness before performance

**Decision:** Prioritize correctness over performance during the current
design and implementation work. Establish behavior, invariants, failure
handling, and recovery correctness before considering optimization.

**Reason:** The first goal is a dependable library with well-defined
behavior. Performance matters in the final library, but is not a
reason to add complexity prematurely.

**Still to decide:** Revisit performance requirements only when correctness
is established and concrete workloads or measurements make the tradeoffs
clear.

## ISAM-03: Function result and errno contract

**Decision:** Status-returning functions use status_t with success and
failure, matching the Highlander convention. The temporary standalone
definition in isam.h is an opaque pointer sentinel type, not an integer
error code. Constructors return a pointer or NULL, destructors return
void, and some accessors return values directly. On operational failure,
errno conveys the cause. Return failure or NULL unchanged if a lower
layer already set errno; use fail(cause) when establishing the error.
Success need not clear errno. Preconditions are assertions, not runtime
error handling. Invalid persistent data must be checked in all builds.

**Source and compatibility:** C-ISAM functions return a nonnegative value
on success and a negative value on failure, with the reason stored in
`iserrno` (C-ISAM Programmer's Manual 1-19). Appendix C defines C-ISAM
error names and values, including `EBADARG` 102, `EENDFILE` 110, and
`ENOREC` 111 (C-5 to C-6). Highlander has no promised C-ISAM API/ABI
compatibility (MANIFEST.md, “Purpose”), so
this is an intentional API adaptation. The manual does not require using
the C `errno` variable.

**Still to decide:** Map each failure condition to an appropriate
`errno` value, including corruption, duplicate keys, end-of-range, and
resource failures. Record those mappings in DESIGN.md and eventually REQUIREMENTS.md before
implementation. Do not reuse C-ISAM numeric error values as `errno` values.

## ISAM-03: Positional byte I/O

**Decision:** Introduce an internal `struct isam_io_ops` interface
with a borrowed context and read/write callbacks. Backend-local
descriptors are int, runtime offsets are off_t, and buffer lengths
and transfer counts are size_t. Require eight-bit bytes and at least
64-bit off_t using compile-time assertions. Do not change the ABI with
_FILE_OFFSET_BITS. Persistent offsets use explicitly encoded
fixed-width integers, validated before conversion to off_t.

The descriptor (fd) is an opaque backend-local token valid only
while the file is open. Reserve file_id for persistent file identities.

Each transfer callback attempts one nonzero-length positional
transfer of at most SSIZE_MAX bytes and returns success or failure.
Success reports the actual byte count,
including a short transfer or zero. Failure preserves the errno
supplied by the callback; the dispatch functions leave the caller's
transfer count unchanged. Failure makes no promise about the state
of the destination buffer or the file, except that EINTR means no
bytes were transferred by that attempt.

Read/write dispatchers do not retry EINTR, loop over short
transfers, buffer data, synchronize storage or acquire locks.
Exact transfers and their retry policy are separate operations above
this primitive. This keeps the backend replaceable by memory,
fault-injection and transaction implementations.

**Decision:** Open and close are also callbacks. Open existing files
without creation or truncation. Create new files exclusively. Open
failure leaves the output descriptor unchanged. Close consumes it,
including on failure; do not retry close on the Linux target.

The stateless POSIX backend uses the nonnegative descriptor as its
backend-local token, without a separate table. It opens read/write
with O_CLOEXEC and creates files with mode 0600 subject to umask.
Descriptors may be reused after close. Higher layers must not
interpret the token or serialize it as a persistent identity.

**Decision:** The POSIX backend maps positional reads and writes to
pread and pwrite. Get size uses fstat and reports a nonnegative off_t.
Sync uses fsync. Each operation attempts the system call once and
propagates errno. Sync covers the open file, not its parent directory
or a multi-file transaction.

**Decision:** Exact read and write operations preflight the end
offset for overflow (EOVERFLOW), retry EINTR, and advance buffer and
offset after short transfers. An unexpected EOF or successful
zero-byte write returns EIO, preventing a zero-progress loop.
Other errors propagate without retry. A failed exact transfer can
have transferred a prefix; no rollback or durability is promised.

**Still to decide:** Durable file identities.
Extend the interface as each operation is implemented and tested.

## ISAM-03: Text collation

**Decision:** Plan for a separate text key type and a configurable
comparison callback, independent of the storage I/O backend.
A composite key may use different comparison rules per key part.

Persistent index metadata must identify the collation rule and,
where applicable, its version. Never persist a callback address.
Resolve the rule to a function and context when opening an index.
A changed ordering rule may require rebuilding the index; do not
silently use an incompatible comparator on an existing tree.

**Still to decide:** The public registration API,
collation identifiers, versioning and compatibility checks.
Implement and test these when key comparison is introduced.

## ISAM-03: Fixed-length data file, format version 1 (0019)

**Status:** Approved in 0019; header, file lifecycle, insert and get
implemented through 0024. Independent-process tests passed in 0025.
The initial implementation supports inserting and reading fixed-length
records without indexes, deletion, locking or transactions. It uses our own
format; it does not promise C-ISAM disk compatibility. Variable-length
records remain a requirement for a later milestone.

### File types and byte order

The eight-byte magic identifies the file type. Use HISAMDAT for
data files. Reserve the names HISAMIDX, HISAMWAL and HISAMVAR for
possible future index, log and variable-data files; their formats
are not defined or implemented here.

All multi-byte integers in ISAM-owned metadata are unsigned and
little-endian. Encode and decode them explicitly without assuming
native structure layout or alignment. No byte-order marker is needed:
there is exactly one byte order for our metadata. Application payloads
are opaque bytes. ISAM does not marshal C structures, strings or
application integers; their representation is the caller's choice.

### Header layout (DAT-HEADER-1)

Offsets and widths are in bytes. The header is exactly 128 bytes.

| Offset | Width | Encoding | Name | Version 1 value |
| ------ | ----- | -------- | ---- | --------------- |
| 0 | 8 | ASCII, no NUL | magic | HISAMDAT |
| 8 | 4 | uint32 LE | format_version | 1 |
| 12 | 4 | uint32 LE | header_len | 128 |
| 16 | 4 | uint32 LE | record_format | 1 (fixed-length) |
| 20 | 4 | bytes | reserved | all zero |
| 24 | 8 | uint64 LE | min_record_len | positive |
| 32 | 8 | uint64 LE | max_record_len | equals min_record_len |
| 40 | 88 | bytes | reserved | all zero |

The header contains no record count, free-list head, high-water mark,
persistent file ID, index definition, timestamp, checksum or WAL
position. Reserved bytes have no meaning in version 1. Creation
writes them as zero; a version 1 reader rejects nonzero reserved
bytes rather than interpreting unknown metadata. New semantics
require an explicit compatibility decision and, where necessary,
a format version change.

An empty data file consists of exactly this header. Creation
rejects an existing path and does not silently discard index or
variable-length schema definitions. A fixed-length schema has
equal, nonzero min and max lengths.

### Record slots (DAT-SLOT-1)

Each slot contains one status byte followed by the exact record
payload:

| Slot-relative offset | Width | Meaning |
| -------------------- | ----- | ------- |
| 0 | 1 | state; 0 = deleted, 1 = live |
| 1 | record_len | opaque payload, ignored if deleted |

All other states are invalid. As of 0051g the state byte alone
determines whether a slot is live. The header version and slot
geometry are unchanged. Older checkers and reuse code may reject
deleted slots containing nonzero bytes.

No padding, stored record number, or per-slot length is present.
Slots begin immediately after the header. Alignment of payload
bytes on disk is not promised; read bytes into caller buffers.

### Record identity and allocation

The record ID is a uint64_t, numbered from 1. Zero is reserved.
IDs identify slots, not application objects with permanent identity.
The future reuse policy must account for stale record IDs.

For a file with validated header fields:

    record_len = min_record_len = max_record_len
    slot_len   = 1 + record_len
    data_len   = file_size - header_len
    nslots     = data_len / slot_len
    offset(id) = header_len + (id - 1) * slot_len

The entire slot lies within the file for IDs from 1 through nslots.
Validate all lengths, conversions, additions and multiplications
before use. The file must be at least header_len bytes, and data_len
must be an exact multiple of slot_len. The record and slot lengths
must fit size_t and off_t; for the first milestone the slot must
also fit within SSIZE_MAX, the exact I/O transfer limit. Never
allocate memory directly from unchecked header fields.

The first allocation strategy is append at EOF:

    new_id     = nslots + 1
    new_offset = file_size

Check the new ID and end offset for overflow before writing.
Allocation belongs behind an internal record-slot allocation
function, independent of key comparison, indexing and byte I/O.
The allocation function selects an ID and location; it does not
promise atomic reservation or concurrency in this milestone.

There is no persistent allocation counter in version 1. The file
size is the source of the append boundary. Do not preallocate by
extending the logical file size, since that would be mistaken for
record slots. Later we may cache the size under the appropriate
locking discipline.

Free lists, bitmaps, high-water marks, preallocation and alternative
reuse policies are deferred. Compare the algorithms with relevant
append-heavy and high-churn benchmarks before making them
configurable. The slot format reserves room for state, but no
space-management metadata or callbacks are added speculatively.

### Validation and provisional error mapping

These are observable contracts, to be verified in the
implementation patches. Validate on-disk input in debug and release
builds. Never rely on assertions for corrupted persistent data.

- A wrong magic is not an ISAM data file (EINVAL).
- A recognized magic with an unsupported version or record format
  is rejected (ENOTSUP).
- A short header, incompatible version 1 header length, nonzero
  reserved bytes, zero or unequal record lengths, or partial slot
  is malformed (EIO).
- A valid encoded length or new offset which cannot be represented
  by the supported runtime types is rejected (EOVERFLOW).
- Retrieval of an absent record ID fails with ENOENT; it does not
  read past EOF. A present slot with invalid state fails with EIO.
- Underlying I/O errors retain their errno.

Opening validates the header and file geometry, not every payload.
Retrieval checks the individual slot state. A read-only consistency
checker scans all slot states and validates the layout; it must not
repair, truncate, or rewrite the file. This is implemented in 0026.
Arbitrary payload corruption cannot be
detected by this format.

At this milestone, successful close followed by independent-process
reopen must preserve the bytes. An unsuccessful append may have
left a partial slot; detect inconsistent file geometry rather than
silently treating it as a valid record. No rollback, crash-recovery,
concurrent-writer or power-loss durability guarantee is made yet.
Do not acknowledge a failed append as a successful insert.

### Acceptance cases

These cases specify acceptance criteria, not a blanket claim of completed
tests. Consult TODO.md and isam_test.c for current test evidence.
Use exact expected bytes independent of the encoder.

| Case | Expected result |
| ---- | --------------- |
| Create fixed 4-byte schema | 128-byte header, identical to fixture below |
| Insert a 4-byte payload | ID 1; file size 133; live byte and payload at offset 128 |
| Insert two payloads | IDs 1 and 2; offsets 128 and 133; file size 138 |
| Reopen | Validate header and geometry; retrieve identical payloads |
| Wrong magic | EINVAL; no writes |
| Unknown version or record format | ENOTSUP; no writes |
| Wrong header size or nonzero reserved byte | EIO; no writes |
| Zero or unequal fixed lengths | EIO; no writes |
| Truncated header or trailing partial slot | EIO; no writes |
| Invalid slot state | Retrieval and checker report EIO |
| Length or offset exceeds runtime range | EOVERFLOW; no storage modification |
| Missing ID | ENOENT; no read beyond EOF |
| Index or variable-length schema at create | ENOTSUP; no file created |
| Existing file at create | EEXIST; original bytes unchanged |
| Inject metadata read/write failure | Preserve errno |
| Independent writer and reader processes | Identical record bytes |

Example header fixture (4-byte fixed records), in hexadecimal:

    0000: 48 49 53 41 4d 44 41 54 01 00 00 00 80 00 00 00
    0010: 01 00 00 00 00 00 00 00 04 00 00 00 00 00 00 00
    0020: 04 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
    0030-007f: all zero

With the two payloads de ad be ef and 11 22 33 44, bytes starting
at offset 128 are:

    01 de ad be ef 01 11 22 33 44

### Review and compatibility boundary

The initial layout and error mapping were approved for immediate
implementation. During development test data may be recreated;
no migration support is promised.
Slot-format changes remain more disruptive than changing the
allocation algorithm behind its interface.

### Data file lifecycle (0021)

A file object is allocated closed with fd = -1. Open borrows an
open environment until close; the environment counts its open file
objects and must not be closed or freed while any remains open.
Close consumes the descriptor even on error and resets the file
object. Failed open leaves the object closed and reusable.

Originally (0021), only a single relative basename was accepted.
From 0023 through 0030d the caller supplied the data filename.
Since 0030e, create and open append .dat and .idx to a base name.
Subdirectories must exist. The OS resolves repeated separators,
dot, dot-dot and symbolic links. No containment is
promised, and the caller is responsible for trusted paths. A leading
slash in name does not override the environment prefix. Both strings
must be nonempty. In 0051k2 resolve the environment directory at
open so later working directory changes cannot redirect access.

Create validates the schema and encodes the header before creating
the file exclusively. It writes exactly the header and closes the
descriptor. If writing or closing fails, attempt to unlink only the
file just created and preserve the original errno. Unlink is a
backend callback. Cleanup can itself fail and leave a file behind;
no rollback guarantee is made. Concurrent path changes are outside
this milestone. Zero-length, variable-length and indexed schemas
are unsupported (ENOTSUP).

Open reads and decodes the header, then validates file geometry.
If any step fails after acquiring a descriptor, close it without
overwriting the original error. No slot contents are scanned yet.

The environment uses the default POSIX I/O table. An internal
configuration function can replace it while closed, borrowing the
table and context until replaced or the environment is freed.
This enables deterministic metadata read/write failure tests.

### Fixed-length append path (0022, extended by 0030e)

Insert requires an open file and a source buffer at least as large as the
configured record length. The internal slot allocator obtains the
current file size through io_ops, validates its geometry and
calculates the next ID and offset. Check the end offset and ID
before any write. Open and allocation share the geometry validator.

Write the live state byte and then the payload using exact I/O.
This avoids an allocation and a copy of the payload. Short writes
and EINTR follow the existing exact I/O policy. Return the ID only
after both transfers succeed; leave the output ID unchanged on
failure. An unsuccessful append may leave a partial slot. A later
append or reopen rejects inconsistent geometry with EIO. After a
failed write attempt the active pair is unavailable (0051m).
No automatic truncation, sync or rollback is performed. See 0051l
for operation locking.

## ISAM-03: Transaction and concurrency direction

The public API separates ordinary record operations from explicitly
transactional operations. Ordinary reads must not need a caller
transaction. An explicit transaction spans multiple files within
one environment. No such transaction is implemented yet.

### Concurrency and administration (0044a2)

The current ownership rule is 0051k2 below. Earlier single-owner
rules still apply to writers. For operation latches see 0051l.

### Independent environments and failures (0051j9)

**Decision, updated in 0051k2.** Keep the registry, its mutex
and each logical file's latch in one isam_env. Multiple instances
can serve independent database areas in one process, including a
migration source and destination. Each has its own configuration,
I/O backend and future transaction, log and recovery domain. No
process_start(), process-wide file registry or global failure list.
The application owns schema conversion and cutover. There is no
cross-environment commit.

#### Shared readers or one writer (0051k2)

C-ISAM 7.2 separates access (1-32, Figure 1-14) from exclusive
use (1-33 and 4-8, ISEXCLLOCK until isclose). ISINPUT allows
read-only access. C-ISAM also supports concurrent programs using
record locks (4-11 to 4-12). Keeping the choices separate likely
let programs avoid unnecessary exclusion. Our latches and future
transaction state belong to one instance. We can share immutable
data across instances but cannot coordinate independent writers
or let external readers observe a writer's intermediate changes.

This revises 0044a2 and 0051j9. Use isam_env_open() for exclusive
read/write ownership. Use isam_env_open_readonly() for shared
read-only ownership. The same rule applies within and across
processes. Query an open instance with isam_env_is_readonly().
Never convert a lock. Drain handles and close before changing
modes. A failed open returns NULL. Close
consumes ownership even when reporting a late close error.

On local Linux each instance independently opens the resolved
directory with O_DIRECTORY and O_CLOEXEC. Use flock(2) with
LOCK_NB and either LOCK_SH or LOCK_EX. Map EWOULDBLOCK to EBUSY.
Keep other errors. An open file description gives independent
claims even in one process. Directory locking needs no lock file
or write access on a read-only mount. Whole-object claims require
no byte ranges. No ownership syscall is needed per record.

Directory aliases reach the same lock. Distinct directories can
still name the same components. Before reading mutable metadata,
the first attachment pins both actual descriptors in data then
index order. POSIX duplicates each with F_DUPFD_CLOEXEC and takes
the corresponding flock. Each duplicate shares its original open
description. Other handles in the same instance share these two
guards until the last detach, including pending validation. Failed
setup unwinds partial claims. This costs one directory descriptor
per instance and two guards per active pair.

The registry mutex serializes publication and removal. Only the
internal nonblocking pin and unpin hooks run under it. They must
never wait for another owner, perform data transfers or reenter
ISAM. Ordinary open, metadata validation, worker I/O and latch
waits stay outside the mutex. The operation latch still protects
workers sharing a writable instance.

Locks are advisory. Use cooperating programs on local filesystems.
Keep paths stable, use one common root for the entire database and
exclude external creation, replacement and maintenance. No subtree
lock or directory scan is implied. Component locks protect active
pairs across roots, not unopened aliases or an offline copy made
through another root. After fork, inherited open descriptions can
retain locks until exec or exit. Do not use inherited handles.

The bcheck CLI takes shared locks on the containing directory and
both components. The benchmark releases its writer around the CLI.
Low-level checks still require caller exclusion. Check a consistent
copy or use the owner for online administration.

**Status:** Implemented for the current pair. No disk changes.
A future temporary freeze of a writer (HI-CON-006) must retain
exclusive ownership. When recovery state exists, reject shared
open if recovery is required. Only an exclusive owner may recover.
There is no persistent recovery indicator or WAL today.

#### I/O diagnostics by environment and thread (0051k3, 0051k4)

CIS72-ERR-001 separates the system error from the operation and
file involved. The compact iserrio encoding likely made both easy
to return in one integer. We keep errno and use named enum fields
instead of copying historical bit assignments. The application
controls logging. No callback, log destination or message history
is needed in the library.

isam_last_error(env) returns the calling thread's I/O details for
that environment, or NULL if unavailable. Copy the borrowed value
before this thread's next fallible call on that environment, thread
exit or environment close, whichever comes first. Inspection preserves
errno. The cause field saves the original errno because a migration
worker can encounter another error in the destination before it
reports a source failure. A success or a logical rejection clears
only the calling thread's entry for that environment. Constructors
and schema operations have no environment and leave entries alone.
A public environment close leaves only errno on failure.

Each environment reserves one pthread key at construction. Failure
to create the key fails construction with the pthread error in errno.
Allocate a slot only on the first I/O failure for each thread in
that environment. If allocation or binding fails, preserve the
primary error and return NULL on inspection. Retry on the next
I/O failure. Register new slots under the environment mutex after
releasing file latches. Subsequent access needs no registry lock.

Deleting a key does not free its values. The environment owns the
list and frees it at destruction after all users have stopped.
This keeps a slot per thread that reported an I/O error, including
workers that have exited. A new worker starts empty even if a
thread ID was reused. No exit callback needs a live environment.
The thread-local transfer state holds only temporary values for
one non-reentrant call. Copy the primary failure to the calling
thread's environment slot before returning to the application.

The diagnostic names a backend operation and directory, data or
index component. Open includes path resolution
and checks performed by the open callback. Lock includes acquiring
a component guard. Identify and size are distinct operations even
when the POSIX backend uses fstat for both.

Read and write report the offset of the first byte still required.
Advance it after a short transfer. Retry EINTR without publishing
it. Report zero progress during an exact transfer as EIO at the
current offset. All other operations use -1, so header offset zero
remains unambiguous. A complete read followed by rejection of
malformed bytes has no transfer error.

Begin a fresh diagnostic before fallible work, including logical
rejections. The shared file lock helpers cover CRUD, IDs and scans.
Remember the active index descriptor by value for this call only.
The remaining transfer descriptor is the data component. Bind the
index again before its metadata read after constructing the schema.
Open, create, ownership and close sites know their component directly.
Extend this mapping when introducing .var. Do not infer a role from
a path suffix or retain a handle pointer. Internal callbacks must
not reenter ISAM.

Only report a close failure if it determines the public result.
Ignore errors from cleanup after an earlier failure, even when the
first error has no I/O diagnostic. Reporting does not take a file
out of service by itself. See the write failure rule below.

#### Active pair failure (0051m, interim)

C-ISAM 7.2 p. 5-9 describes transactions, locking and recovery.
It does not specify this pthread policy. Without undo, a failed
write can leave a mixed payload even when bcheck passes. A failed
callback need not report progress. Track write attempts alongside
the existing per-thread I/O diagnostics for one non-reentrant call.
If that call fails, mark the shared pair under the write latch,
even if a later read or sync produced the error. Successful retries
and rejection before the first write leave the pair available.

Check the flag after acquiring the latch, including during open.
The writer retains its error. Later access returns EIO without
reading the payload. Close remains available. Last detach discards
the flag. The application must stop and arrange verification or
recovery. This neither repairs files nor protects a fresh owner.

#### Failure lifetime (0051m2, deferred pending WAL design)

Extend the active-only list in 0051k. Once HI-IDX-005 applies,
mark the existing entry before releasing access. Keep the first
cause with the identity for inspection, even after the reporting
thread exits. Retain failed entries at zero references. Recording
failure must not depend on allocating memory or writing to disk.
Healthy entries still disappear on last detach.

Stop ordinary access to the affected logical file, including
pending opens. Keep cleanup, administrative inspection and unrelated
files available. Serialize publication even between readers holding
shared latches. Avoid upgrading a held read latch. Specify the
outcome for readers already admitted before coding 0051m2.

Since 0051k8a2, inspect retained errors before closing the public
environment. Close requires quiescence and destroys the handle.
The deferred 0051m2 design must address recovery across a fresh
open before relying on retained identities.

This deliberately ends protection at the object boundary. A new
owner does not inherit the previous owner's memory. An application
must collect diagnostics before close. The Beep service must obtain
ownership, run recovery when available, then validate all expected
tables and schemas before admitting clients. Exit on failure. Reuse
the paired checker behind bcheck. A successful structural check
cannot prove that a multi-file transaction committed.

### File locks and read visibility (0051h)

This replaces the same-file writer and promotion rules of 0044a2.
The first implementation trades parallel writes within one file for
a simpler rollback protocol. A long transaction can block unrelated
updates in that file, including updates to different users. Measure
this cost with the Beep workload before changing granularity.

C-ISAM 7.2 offers manual file locking and per-read ISLOCK. We keep
the choice per read, automate file locking and make protection the
default to avoid accidental dirty reads. See the manual references
and acceptance cases in REQUIREMENTS.md, HI-CON-001 to HI-CON-003
and HI-CON-007. Transaction locking remains a design decision.
See 0051l for per-call protection.

**Ownership.** Begin without declaring files. Acquire locks as the
transaction touches them. All handles for one logical file share
one lock state covering .dat, .idx and any future variable data.
The transaction owns its locks across calls. A worker thread, file
descriptor or individual handle is insufficient to identify the
owner. Transactions on disjoint files can write concurrently.

| Operation | Required logical lock | Lifetime |
| --- | --- | --- |
| Ordinary protected read outside a transaction | Shared | One call |
| Protected transaction read | Shared or own exclusive | Transaction |
| Explicit dirty read | No new lock | Preserve all existing locks |
| Mutation in a write transaction | Exclusive | Transaction |

Acquire protection before searching, including unsuccessful lookups.
A transaction may read its own changes. Repeated requests by the same
owner reuse its lock. Promote shared to exclusive atomically only
when the requester is the sole reader. Never drop protection to try
an upgrade. No downgrade is needed. Release transaction locks only
after commit or completed rollback, across all affected files.

**Conflicts.** Allow multiple readers or one writer. A conflicting
logical lock request fails immediately with EAGAIN. The caller must
roll back the explicit transaction and retry the entire unit of work
if appropriate. Keep prior locks until rollback finishes. A caller
outside a transaction can retry the read. No waiting for transaction
locks means no cycles of lock waits. Repeated retries can still
starve. Never retry an uncertain commit as a lock conflict.

**Read choice.** Keep isam_tx_record_get() protected and plan a
separate isam_tx_record_get_dirty() with the same arguments. Both
read and write transactions can mix the two calls. A transaction
mode alone cannot express this choice. For example, check a block
under protection and read a provisional vote count in the same
transaction. Dirty results can disappear on rollback. A later
protected read must check the data again before relying on it for
authorization, integrity or a write. A dirty read gives no snapshot
or guarantee of consistency across calls or files.

**Physical access.** Even dirty reads must synchronize with physical
changes. Protect the path from index lookup through copying the
record, or revalidate it under protection. A reader may observe a
completed change before commit, never a torn record, half a split
or an index entry paired with an unrelated slot occupant. A dirty
read can wait briefly for this work. HI-IDX-005 still applies.

For 0052, keep traversal independent of a permanent page address.
Use the full key and record ID to distinguish duplicates even after
a partial search. A cached path may become stale after a split,
deletion or page reuse. Revalidate or seek again before using it.
Start with serialized cursor tests, then test workers. Decide binding,
lifetime and separate dirty entry points before concurrent use.

**Immediate update.** Apply record and index changes during the
operation. If A renames boa to bjorn, B cannot insert boa in that
file until A finishes. This protects undo without a separate key
reservation table or collation-aware lock hashing. Normal uniqueness
checks still use the index comparator. Rollback must undo
the transaction's later operations first, including slot reuse.
Keep the existing recovery direction below. The WAL protocol, sync
ordering and handling of interrupted recovery remain open.

### Worker handles and operation safety (0051i)

Audit of 0051h. This is a plan, not permission to run current code
concurrently. Qualify existing calls before 0052. C-ISAM 7.2 describes
file and record locking (4-9 to 4-12) and per-file ID generation
(isuniqueid, 8-64). Those sections do not define how pthread workers
share Highlander objects. One handle per worker keeps cursor state
and borrowed schema lifetimes local. It does not isolate file bytes.

**Observed failure.** A scratch probe against 0051h opened two handles
serially on a new file with one-byte records. Two workers each called
isam_unique_id and then inserted a different byte. A write_at wrapper
rendezvoused both workers immediately before the first write of each
operation. In ten out of ten runs both ID calls returned 1 and both
inserts reported slot 1. The file held one slot (32770 bytes) and
paired bcheck passed. The final bytes cannot reveal a lost successful
insert. This deliberately violates the 0051h serialization requirement.
The probe is diagnostic only. A correct implementation cannot let both
workers reach that barrier. See HI-MT-002 for the regression test.

**Gaps identified at 0051h**

1. isam_env.c increments and decrements nfiles without synchronization.
   Separate handles still race on that counter during open and close.
   isam_file_open reads data metadata before opening the index. An
   overlapping append or allocator write can expose transient geometry
   or a mismatched pair before the new handle is even published.
2. isam_record_insert samples size and peeks at the free list before
   appending or popping. Two writers can select the same offset or ID.
   Append writes the live byte before the payload. Delete marks the
   slot before pushing its ID. Reuse pops before writing the payload
   and publishing the live byte. Protect both files as one unit.
3. Get and update check state separately from the payload transfer.
   Short transfers can mix versions. A delete and reuse in the gap
   can redirect a write to a different occupant. Positional I/O and
   protection around individual callbacks do not close these gaps.
4. isam_dat.c reads the last ID, writes two copies and syncs. Both
   isam_unique_id and isam_set_unique need the same exclusion through
   sync. Matching copies cannot detect a lost increment.
5. isam_cursor.c scans size and state separately. Protect each move.
   Cursor get delegates to record get. Acquire protection once to
   avoid recursive locking. Between calls a physical slot can still
   disappear or acquire a new occupant. No cursor owns a snapshot.
6. isam_file_internal.h has no shared failure state. Releasing a lock
   after a partial write can expose damage to the next worker. Mark
   the pair unavailable under protection first (HI-IDX-005).

**Proposed implementation boundary.** Start with one operation latch
per logical file shared by all its handles. Protect a whole public
call including validation, short transfers and error handling. Keep
the latch independent of the transaction locks in 0051h. Contention
on a short internal latch can wait. No transaction, retry of a
partially written operation or WAL is required to test exclusion.
Disjoint files must progress while one worker is stopped in I/O.

Keep environment bookkeeping separate from file I/O. Resolve both
open components and join the shared state before validating mutable
metadata. An fd, pathname or handle address alone is insufficient.
At 0051i io_ops lacked a backend identity operation. For 0051k
review a backend identity query on open descriptors (POSIX device
and inode for each component). Alias pairs must share protection.
Reject conflicting pairs sharing just one component. Account for
pending opens and failed closes before retiring shared state. Do not
clear a known failure by detaching the last handle. See 0051j9 for
retention through environment close. No persistent ID is added.

Open the environment and create files before starting workers.
Keep paths and backend configuration stable. A shared callback
context must tolerate concurrent calls, including on different
files. Join workers and close handles before environment teardown.
Keep offline checks, external file changes, other environments on
the same files and competing processes outside this first test.
HI-CON-004 remains required. Private tree helpers still require
caller exclusion. Integrate them under the operation boundary in
0052 and 0053 rather than exposing raw page calls to workers.

### Allocation test schedule (0051j, HI-MT-002)

isam_mt_test uses two threads and separate handles opened serially.
The main thread acts as B. A pauses in its first write_at callback
before forwarding the write. Only A arms the thread-local hook.
Two barrier rounds announce the pause and release A. B reserves an
ID on a different file during every pause. An alarm bounds hangs.
No sleep or elapsed-time threshold establishes contention.

At 0051j the normal test used a caller mutex. Bypassing it in
mtprobe reproduced two successful issuances of ID 1 and two
successful inserts at slot 1. From 0051l both targets use the same
regression test without that mutex. A test-only linker wrapper
tries the requested lock on B's actual pair, checks EBUSY, releases
A and delegates to pthreads. Check the two IDs and slots, reopen,
verify both payloads and issue ID 3. Exercise competing deletes,
reuse, append, raising the ID floor and exhaustion. Check offline.

### Mixed worker stress (0051j1, HI-MT-004)

A barrier starts all workers after serial setup. Each worker
owns a handle, a request stream and a result log. With eight workers
two insert, two read, two update and two delete. Repeat that role
sequence for larger groups. Below five workers, rotate roles to
exercise all four calls. Start with 512 records. Pick physical IDs
through the highest slot seen so far, including deleted slots.

Each insert and update writes a distinct stamp derived from worker
and request number. Verify all 1024 bytes of every successful read.
Record order before releasing the operation latch. After joining,
close all handles and run the read-only paired checker. Reopen and
replay the logs in that order against an independent slot array and
LIFO stack. Check allocation, ENOENT, observed versions, file size
and every remaining slot. The model takes linear space in the number
of calls. The seed fixes worker request streams. Scheduling affects
the slot range, selected records, reuse counts and final state.

0051l replaces the 0051j1 caller mutex with a test-only wrapper
around pthread_rwlock_unlock. Each worker marks its pending event
before the call. Under the latch it reserves a unique log position
with an atomic increment. Overlapping readers can appear in either
order. A writer excludes all other operations until release.
Recording after return could reverse conflicting calls. Only the
exclusive inserter advances the atomic slot limit used for target
selection. Replay reads the results after all workers have joined.
The workload exercises the .idx record free list. Indexed CRUD
and concurrent tree changes remain separate.

### Shared file identity and handle lifetime (0051k)

C-ISAM 7.2 describes opening and closing files (1-32 to 1-33)
and the trade-off between file and record locks (4-9 to 4-12).
These sections do not prescribe a pthread registry. Highlander
shares the identity and operation latch within one environment.
Descriptors, schemas and cursor counts stay local to each handle.

Open both descriptors before reading either header. The backend
identify callback must return equal identities for aliases and
distinct identities for different open files. POSIX uses fstat on
each descriptor and compares device and inode field by field.
This follows the objects actually opened, including through hard
links and symbolic links. A missing .idx can now fail open before
a damaged .dat header is examined.

Reject one object used for both roles with EIO. Under the environment
mutex, find the exact ordered pair or create a list entry. Reject
any other overlap, including reversed roles, with EBUSY. Pin the
entry before releasing the mutex. The list contains active pairs
only. A linear search costs one scan per open or final detach and
adds no lookup to record access. Never acquire a pair latch or
transfer data under the registry mutex. See 0051k2 for guard hooks.

Hold the pair's read latch across validation of both components.
On failure drop the reference, close both descriptors and report the
original error. A successful open retains the reference until close.
A cursor prevents close of its own handle. Once close consumes the
descriptors, drop the reference even on close error. A reference
covers a pending opener too, so the last detach can safely destroy
the latch. The environment must outlive every call and handle.

The registry cannot detect a swapped compatible pair after its last
reference disappears. There is no new on-disk identity. Do not use
this lifetime alone for the failure state planned in 0051m2.
Keep create, path changes, environment configuration and teardown
outside concurrent access.

Evidence: isam_handles_test races eight handles over sixteen rounds.
A barrier holds an opener at its first metadata read while the last
published handle closes. Check exclusion, reject a mixed pair and
open an unrelated pair before releasing the reader. Exercise failed
validation, failed close, alias paths and cursor lifetime. The wrapped
tests inject failure at both identity queries, both size queries
and the registry allocation.

### Operation latches (0051l)

C-ISAM 7.2 describes application-visible locks and ID allocation
(see 0051i). Our worker handles need a common boundary even outside
transactions. Reuse the pair latch from 0051k. Individual descriptor
locks would leave a gap between a slot change and its free-list
update. A global lock would stall unrelated files during ID sync.

1. Open validation, record get and each physical scan take a read
   latch. Cursor get delegates once to record get. Cursor ownership
   and position remain local. Reuse between calls remains visible.
2. Insert, update, delete and both ID calls take the write latch
   before inspecting file bytes. Hold through all retries, free-list
   changes, output publication and any required sync. An acquisition
   error sets errno before I/O. Release preserves the call result and
   errno on every path. Failed unlock violates an internal invariant.
3. No registry mutex is held while waiting for operation access.
   A handle pins its pair. Backend callbacks must not reenter ISAM.
   No fairness, transaction isolation or rollback follows from this
   latch. See 0051m for containment while the pair remains active.

isam_mt_test also pauses an append after the live byte and an update
after three of eight bytes. Check open, get and cursor positioning
against the paused writer. Hold a reader in I/O while a second reader
completes. Reject lock requests and verify unchanged results.

### Record stack page contention (0051j2)

C-ISAM describes slot reuse (1-37). The page boundaries below
follow our IDX-RECORD-1 layout (0030d). A random workload need
not reach a full page or contend during a change of ownership.

isam_mt_test fills and drains the stack twice via public CRUD.
1531 deleted slots occupy three full pages and one single-entry
page. At depths 1, 511, 1021 and 1531 use the 0051l barriers:

1. Pause delete before publishing the new record head. Ignore any
   earlier dictionary write that only removes a free page. B must
   contend, then insert into exactly the slot A deleted. Delete it
   again to continue filling.
2. Pause insert after detaching the last entry's page and before
   writing its free marker. B must contend, then delete the slot A
   just reused. Insert again and verify the same ID before draining
   the next page.

Check the pair offline after each fill and drain. Reopen and check
both heads and the five-page file size including the dictionary.
Verify every returned ID in reverse order, all restored payloads
and the first append after exhaustion. This exercises the record
stack and free index pages. No B+ tree is involved.

### Physical cursor and ID workers (0051j3)

Use the physical slot semantics in 0033 and the per-file counter
in HI-UNIQUE-001. C-ISAM 7.2 describes isdelcurr (8-25) and
isuniqueid (8-64). Independent worker cursors and the schedule
below are Highlander tests. Each fixture uses fixed records of
1, 127, 4095, 4096, 4097 or 8193 bytes. The state byte counts
toward the slot size, outside the payload.

Five workers share one pair through separate handles. Barriers
separate phases without ordering calls within a phase. Repeat
eight times, starting with three live slots.

1. Both readers hold a position on slot 2. Scan with independent
   cursors in opposite directions during deletion. A scan can see
   the old bytes, skip the slot or lose it between move and get.
2. While the slot is empty, require ENOENT at the saved position
   and a complete scan skipping exactly that slot in each direction.
3. Reuse slot 2 with a new byte pattern. Without repositioning,
   read its entire replacement. Scan while appending. Either the
   old or new tail can be observed. No other slot may be missed.
4. Two issuers each request an ID during deletion and again during
   append. Each phase must return its two consecutive application
   IDs in either order. After all handles close, reopen, require
   ID 33, check all eleven payloads and run the paired check offline.

### Multiple tables in one environment (0051j4)

C-ISAM 7.2 describes file and record locking (4-9 to 4-12).
Our test concerns the process-local registry and operation latches
in 0051k and 0051l. No transaction holds two file locks yet.

1. Stop a users update inside write_at. A second update and an
   open must each observe EBUSY on the users latch before calling
   the blocking pthread primitive. Test-only linker wrappers signal
   those observations to the coordinator. The open path is included
   because it must release the registry mutex before waiting.
2. Complete insert, get, update, get and delete on comments and a
   close and open on posts before allowing the first writer to finish.
   Check that the second users update wins. Holding the registry
   mutex across the open wait would block the posts close and prevent
   the coordinator from releasing the first writer.
3. Start eight workers with separate handles on users (128 bytes),
   posts (512), comments (1024) and votes (32). Six writers visit
   three routes in opposite pairs. Each owns its temporary record
   until deletion. Check both versions byte for byte. The other
   workers scan and reopen in opposite table orders. A temporary
   slot may disappear between cursor movement and get.
4. Each writer requests a per-table ID on its first visit and
   every 64 rounds thereafter to limit sync costs. After joining,
   check each stream, the complete set per table and the next ID
   after reopen. Check both components offline. Only the reference
   record at slot 1 may remain live in each table.

The watchdog samples atomic progress counters every 30 seconds.
A full interval without progress for an active worker or the group
fails the run and reports the active calls. A timeout alone cannot
distinguish slow I/O, starvation and a cycle of waits. Opposite
routes exercise independent calls. Transaction conflicts and retry
behavior need separate tests once transaction locks exist.

### Optional timing jitter (0051j6, HI-MT-004)

The barriers in 0051l through 0051j4 exercise known interleavings.
To explore others, enable jitter only for the mixed workers in
mtstress and mtmulti. At a call boundary the worker can lose its
turn before acquiring a latch. Delaying a read_at or write_at
callback can extend a critical section while peers contend.
Neither pause establishes ordering. Keep the same model, watchdogs
and postconditions. No production code or disk format changes.

Each worker has separate 32-bit generators for call boundaries
and I/O. Delay decisions never consume the record selection stream.
The upper byte selects a requested sleep of 1 to 50 microseconds
for zero, sched_yield for 1 through 7 and no action otherwise.
Retry interrupted sleeps and preserve errno. The scheduler can
resume a yielding worker immediately or extend a short sleep.

For fixed parameters and seed, call decisions repeat. The number
of I/O callbacks can vary with slot reuse and cursor visibility.
The seed cannot reproduce an OS schedule. Collect counters only
after joining the workers. Setup, controlled probes, verification
and the offline checker do not participate.

### Transactions and checkpoints (0051k5, design only)

**Manual evidence.** See CIS72-LOG-001 and the locking observations
in REQUIREMENTS.md. C-ISAM updates indexes when records change
(1-10), retains locks on modified records (5-10) and logs completion
at commit (8-23). Rollback with ISTRANS restores records (8-58).
Even a variable record may occupy a different location afterwards
(5-7). A plausible reason for logging records is to undo just one
transaction after others have changed the same leaf. The manual
does not establish the internal undo or write ordering algorithm.

**Working design.** One WAL per environment covers all its files.
Allow multiple active writers. A worker prepares records privately
to avoid copying and encoding payloads under a shared append lock.
A transaction could own this buffer. Its allocation and reuse are
open. Keep one ordered stream with transaction and stable file
identities. A transaction may span several files. A commit covers
all of them. Acknowledge only after the entire required WAL prefix,
including the commit, is durable. An uncertain commit cannot be
treated as a safe retry.

**Ordering.** Distinguish preparing bytes, appending them and
making them durable. With immediate update and buffered pwrite,
force the required undo information before issuing the corresponding
authoritative writes. Waiting until commit can lose the old data
on power loss. Compare group flush with the simple synchronous
path before adding a logging thread. Deferred update remains an
alternative requiring read-your-writes, reservations and a plan
for failures applying committed changes. No choice of sync batching,
autocommit policy or final on-disk WAL encoding yet.

**Live rollback.** Log full old and new record images, with absence
for the missing side of insert or delete. Use the new image for
committed redo. Undo in reverse transaction order, including the
operation whose write only partially completed. Restore the old
image, slot state and allocation before restoring access. Keep the
pair unavailable if undo fails or consistency is uncertain. Derive
old and new keys from the logged images, never from a torn record.
Search the current tree by key and record ID. If A inserts and B then splits
that leaf and commits, undo A without discarding B or requiring
the original tree shape. Never reuse an uncommitted delete's slot
or let another transaction claim its old unique key. Record locks
alone would miss a collating-equal key on a different record.
0051h remains the file-lock baseline. Before admitting concurrent
writers within one table, revisit HI-CON-001/002, key reservations
and read visibility during delete and rename. Keep physical latches
short and separate from transaction locks.

**Checkpoint A.** Stop new writers in this environment. Let admitted
writers finish commit or rollback. Cover every mutation including
standalone ID changes. Readers can continue subject to normal locks.
Never wait while holding a resource a finishing writer needs.
Synchronize the WAL and all changed components including derived
indexes before publishing and forcing a completed checkpoint.
Only then may older log data be retired, subject to backup needs.
A failure must leave the previous recovery boundary usable. If a
writer cannot finish safely, do not certify a clean checkpoint.

A shared acquisition per writer and exclusive acquisition by the
checkpoint thread is one candidate. Avoid recursive acquisition,
writer starvation and cross-thread unlock. Compare with admission
under WAL synchronization before adding a second shared hot lock.
An unchanged WAL position alone does not exclude a racing writer.

**Crash recovery.** With a proven checkpoint, identify every file
possibly modified since it, including committed and aborted work.
Record that evidence durably before risking an index change. Restore
committed data, schema, ID state and variable storage first. Rebuild
derived trees and free lists for those files. If the affected set
cannot be proved complete, require full verification and rebuild
from recovered authoritative data. A damaged tree may be impossible
to traverse. A rebuild cannot repair torn user data. Retain enough
state to repeat recovery after another crash. The current prototype
has no WAL, persistent recovery marker or automatic rebuild.

**0051m2 deferred.** Define the rollback boundary first. Successful
undo and uncertain file integrity require different handling. Keep
HI-IDX-005 for detected corruption, incomplete physical changes and
failed undo. Resolve containment before releasing access to other
workers. No current guarantee of recovery after partial mutation.

### Worker profiling (0051k5 and 0051k6, HI-PROF-001/002)

Use linker wrapping only in the profile programs. Time pthread
rwlock acquisition directly so the open path is included. The
0051k5 helper timings also included diagnostic setup and missed
open. Do not compare their counts as identical measurements.
Mark operations in the workload. Associate a successful acquisition
with the same thread's next unlock of that latch. Measure from
acquisition return to just before unlock, including any stress
model bookkeeping under the latch. Update both histograms after
unlock. The workloads never nest latches. Measure CLOCK_MONOTONIC
intervals and merge thread-local counts after join. No shared hot
counter or allocation per sample.

Report acquisition separately from hold time. A writer waiting
for a peer doing fsync contributes lock time while the peer counts
sync time. The hold includes that sync. Times are elapsed, not CPU
usage. Compute nearest ranks after merging all workers, using the
upper endpoint of each bucket limited by the exact maximum.

Compare fsync with fdatasync on the same 16-byte ID overwrite.
On Linux fdatasync still synchronizes data and metadata required
to retrieve it, including changes to file size (fsync(2)). Both
can flush other writes to the data file. Results do not establish
the cost of a growing WAL. The none control skips only measured
sync calls. Keep the same ID allocations, writes, locks and data
checks. Use the control to study sensitivity, never as a production
durability setting. See MANIFEST.md for workload differences.

### Administration and recovery (0044a2)

**Administration.** The application decides who may request a mode
change. To freeze an environment, stop admitting writes, drain
existing writers through commit or rollback and keep serving reads.
Apply the freeze to every caller, including the administrator.
The application can serve reads from this environment while it
migrates a copy. It supplies the expected tables and record versions.
Equal record sizes alone cannot establish schema compatibility.
Online backup and read-only bcheck still require a consistent view.
Check original index pages to detect index damage. Repair or
rebuild may require exclusive maintenance access to affected files.

**Recovery.** After an unclean stop, recover the committed state
of all authoritative files together, including schema and ID state.
See 0051k5 above for selective rebuild after a checkpoint. Rebuild
cannot correct an incomplete data transaction.
A clean restart may reuse verified indexes. Decide how to detect a
clean stop and handle interrupted recovery before implementing WAL.
Measure full and selective rebuild times during qualification of
recovery. Live rollback still has to preserve other committed writes.

**First tree.** Follow 2-14 to 2-22 and D-6 for tree semantics.
Use fixed-width entries per index and node type. Start without
compression or sibling links. The manual does not establish the
internal locking algorithm. Keep the initial tree tests serialized.
Fixed entries make offsets and capacity directly testable. A search
path suffices for traversal without maintaining extra links during
splits and deletion. Revisit this choice if tests show a need.
Trace splits, stale paths, page reuse and rollback with dirty readers
before choosing the physical latch protocol.
Only try another algorithm to resolve a failing case or a measured
bottleneck. Compare branches with the same tests and guarantees.

Keep file operations independent of WAL or transaction policy.
io_ops is the boundary for byte-level reads and writes; a future
transactional backend may use it to stage or log byte modifications.
0051k and 0051l synchronize handles and operations.
Transaction locks, a transactional
backend and a checkpoint thread remain future work.

## ISAM-04: Record retrieval (0024)

isam_record_get() uses the existing version 1 layout. Obtain file
size via io_ops and validate geometry; validate the ID before
calculating the slot offset. Read and validate the state byte before
reading the payload. Reject absent records (including reserved ID 0)
with ENOENT, invalid states and partial slots with EIO. Starting
with 0029 deleted slots also return ENOENT. Copy exactly one record.
The caller supplies enough storage (HI-API-002). Leave trailing
bytes untouched. Propagate I/O errors unchanged. Before payload
I/O, dest is unchanged. A payload error may partly modify it.
No data allocation, file modification or transaction is performed.
See 0051l for read protection.

Evidence: check_record_get() in isam_test.c tests an empty file,
both records, reopen, short reads and EINTR, absent IDs including
UINT64_MAX, size/read failures, unexpected
EOF, invalid states and partial file geometry. It checks
destination bytes and persisted bytes. Independent-process
persistence is verified separately in 0025.

## ISAM-04: Independent-process persistence (0025)

The test executable has writer and reader modes. The parent starts
the writer with fork and exec, waits for successful termination
with waitpid, then starts a fresh reader with fork and exec. The
parent passes only the directory name; neither child inherits a
live ISAM object or a descriptor for the data file from the parent
or the other child.

In the original 0025 test the writer creates a file and inserts two
32-byte structs with IDs 1 and 2. It closes all resources and exits.
The reader opens the existing file without a schema object and
retrieves both records in reverse order, comparing every payload
byte against the expected structs. The parent verifies a 194-byte
file (128-byte header plus two 33-byte slots) and cleans up.

Since 0030e, the writer deletes ID 2 before exit and the reader
reinserts its expected bytes before retrieving both records.
Only ID 1 remains live throughout this particular restart test.

Evidence: check_persistence() in isam_test.c, run by make check.
Manual negative controls additionally confirm that the reader fails
if the file is missing or a payload byte has changed.

This verifies ordinary process restart on the same platform and
filesystem. It does not verify power-loss durability, crash
recovery, cross-architecture payload compatibility or simultaneous
access by multiple processes. No production source or persistent
format changes were required for this milestone.

## ISAM-04: Read-only data file checker (0026)

isam_check(env, path) uses the backend and diagnostics of an open
or closed environment. The path remains literal and independent
of the environment root. It opens a regular data file through the
read-only io_ops mode. The POSIX backend uses O_RDONLY, O_CLOEXEC
and O_NONBLOCK, and rejects nonregular files with EINVAL after
fstat; this avoids blocking on a FIFO. Normal file open and create
retain their previous access modes.

The data-file checker and isam_file_open() share the header and
geometry validator, isam_dat_read_metadata(). The checker examines
each slot's state byte and accepts only 0 and 1.
Malformed geometry or invalid state returns EIO; header and
underlying I/O errors follow the existing error mapping. Close
consumes the descriptor and an earlier failure takes precedence
over a close error. There are no writes, truncation or repairs.

The data-only checker reads one state byte per slot with bounded
constant memory. It skips both live and deleted payloads.
The caller must exclude concurrent modifications. Index
checks, richer diagnostics and performance tuning remain separate
tasks.

Evidence: check_data_file() in isam_test.c covers empty files,
valid files, corrupt headers and states, partial slots, read-only
descriptors, nonregular files and unchanged file contents.
check_checker_io() covers short reads and EINTR, size, header and
slot I/O errors, EOF and close failure/error precedence.

## ISAM-03: Optional primary index

C-ISAM 7.2 Programmer's Manual, printed pages 2-11 and 8-17:
a primary index description with zero key parts permits physical
record-number access without a primary key. Additional indexes
may be created later. Highlander therefore keeps zero-index
creation valid. A record ID identifies a storage slot; a user
primary key identifies an application record. Do not create a B+
tree solely for direct fixed-slot record-ID lookup. Design
persistent index definitions, optional primary-key semantics,
and physical-order cursors in their respective tasks.

## ISAM-04: Standalone bcheck (0027)

Historical CLI behavior through 0030e. See 0030f below for the
current base-name interface. isam_check(env, path) remains data-only.

Build the utility with make bcheck (also included in make all and
make check). It is placed in .build/$(TOOLCHAIN)/$(BUILD)/bcheck
alongside the library. The command accepts one nonempty filename:

    .build/gcc/debug/bcheck example.dat

The utility calls isam_check(path). It prints "path: OK" to stdout
and exits 0 if the file passes; on a check failure it uses perror
to report the path and errno to stderr and exits 1 on GNU/Linux.
Missing, empty or extra arguments print usage to stderr and exit 2.
No options, automatic suffixes, repair or locking are provided.
A path is taken literally, including spaces. The caller must
exclude writers while checking.

Evidence: bcheck_test.sh runs as part of make check. It creates a
fixture via the existing persistence writer and checks valid read-only and
corrupt data files, missing paths, usage, exit statuses,
stdout/stderr and unchanged file contents. The CLI adds no new
file-format or consistency semantics.

## ISAM-04: Fixed-length record update (0028)

Replace the payload of an existing live record using the record's
existing ID and offset. Write exactly the configured
record length. Retrieval and update share the slot location and
state validation functions. An absent ID returns ENOENT; invalid
geometry or state returns EIO. Propagate backend errors unchanged.

Write the exact payload via io_ops, without rewriting the state or
header. The ID, file size and neighboring slots are unchanged on
success. No allocation or format change is needed. See 0051l for locking.
A partial write followed by an error can leave
mixed old/new payload bytes, which the structural checker cannot
detect. There is no rollback or power-loss guarantee yet.

Evidence: check_record_update() in isam_test.c verifies exact bytes,
short writes, reopen/readback, unchanged neighbor and geometry,
absent IDs, invalid state, size/read/write errors, partial payload
writes and rejected retry. The test also runs isam_check(env, path) after the update.

## ISAM-04: Fixed-length record deletion (0029, revised 0051g)

C-ISAM 7.2 (1-37 and D-7) describes a deletion marker without
requiring a payload overwrite. We keep our leading state byte.
Delete writes state 0 and pushes the ID onto the free list in .idx.
This saves a record-sized write on delete and a record-sized read
on reuse. Index slack and released pages still follow HI-ERASE-001.

Get, update and delete return ENOENT for absent or deleted IDs.
Invalid states or geometry return EIO. The paired checker verifies
that the free list matches the deleted slots. A failed push can
leave a deleted slot unlisted. There is no automatic rollback or
crash recovery.

Anyone with raw file access can read the old bytes until overwritten.
Reuse writes the entire new payload before setting state 1. A failed
reuse can leave a mixture of old and new bytes in a deleted slot.
Retained bytes cannot substitute for undo information.

Evidence: check_record_delete() covers state write failure, verified reopen,
short writes, reopen, neighbor preservation and full replacement of
an 8193-byte payload. Pair tests inspect partial replacement writes
and failed free-list updates. Both checkers accept arbitrary bytes
in deleted slots.

### Delete ordering with indexes and transactions (0029a)

Accepted requirements for future indexed and transactional deletion.
The current unindexed implementation does not provide these guarantees.

ISAM must preserve the original record bytes until all necessary
keys have been extracted and the required undo information has
been secured. Before modifying persistent data or indexes, satisfy
the write-ahead logging requirements of the transaction protocol.

Within the same transaction:

1. Read the original record and extract all of its index keys using
   the applicable index definitions and collation.
2. Secure the required before images and prepare the logged changes.
3. Remove the record's entries from every affected index. For a
   nonunique key, remove only the entry for this record ID.
4. Mark the slot deleted and update the free list.
5. Commit only after all changes have succeeded. On failure, roll
   back or recover both the record and every affected index.

Cascading deletion is an application responsibility (e.g. beepdbd).
ISAM does not interpret foreign keys or application relationships.
The application must identify dependent records while the relevant
keys remain available, delete dependents before their parent, and
include the entire cascade in one transaction spanning all affected
ISAM files. Protected readers must never see intermediate changes.
Explicit dirty reads may see them (0051h).
Cycles or shared dependents require an application-defined policy.

Acceptance tests must cover:

- Multiple indexes, including duplicate keys and composite keys.
- A parent and multiple levels of dependent records in separate
  files, with unrelated records and duplicate keys left intact.
- Failure between index deletions, the state change, free-list
  update and commit. Verify all records and indexes after recovery.
- Rollback restores original payloads and index entries. Successful
  commit removes all affected entries and marks the slots deleted.
- Reusing a deleted slot must not revive old index entries.

Preserving before images for undo and replication means that old
payload bytes may remain in logs or backups after record deletion.
Define their retention and eventual erasure separately.

## ISAM-03: Disk-backed data-slot free list (0029c review)

**Decision:** Adopt the C-ISAM approach of storing the data-record
free list in the .idx metadata file, including files without user
indexes. Use bounded working memory. The .dat slot layout and
zero-payload rule remain unchanged. Physical slot IDs may be reused;
applications must use their own keys for permanent identity.

**Reason:** The dictionary in C-ISAM distinguishes free data
records from free index blocks (D-2). A disk-backed list avoids
requiring a full in-memory map or scanning the entire data file for
each ordinary insert. State bytes remain the record-liveness
authority; a derived free list must agree with them.

**Open:** Define the .idx header, component naming and lifecycle,
node size, list entry and link encoding, ordering, allocation of
list nodes, consistency checks, and I/O failure semantics before
implementation. D-6 does not resolve the original list-node encoding.
The existing .dat files must not be silently replaced or interpreted
as belonging to an unrelated index file. Cross-file atomicity
requires eventual transaction/recovery support. Until it exists,
document and test failure behavior and do not claim crash safety.

**Status:** Architecture accepted by maintainer. No format changes
or implementation in this documentation patch.
Requirements: CIS72-ALLOC-002, HI-ALLOC-002, HI-ALLOC-003.

## ISAM-03: Index dictionary page, version 1 (0030a)

**Decision:** Use 4096-byte index pages, numbered from 0. Page 0
contains the dictionary. A null page reference is zero; the first
allocatable page is 1. Page offsets are page_id * page_size.
All persistent integer fields use unsigned little-endian encoding.
Do not write native C structures to disk.

C-ISAM's D-2 dictionary has separate free data-record and index-
node list heads. We retain this distinction but use 64-bit page
identifiers and 4096-byte pages rather than the original documented
512/1024-byte nodes. Derive the next append position from file
geometry rather than duplicating the next-page counter on disk.

### IDX-DICT-1 (superseded by IDX-DICT-2)

| Offset | Width | Encoding | Field |
| ------ | ----- | -------- | ----- |
| 0 | 8 | ASCII, no NUL | HISAMIDX |
| 8 | 4 | uint32 LE | format_version = 1 |
| 12 | 4 | uint32 LE | page_size = 4096 |
| 16 | 8 | uint64 LE | positive data record length |
| 24 | 8 | uint64 LE | free_record_head (page ID or 0) |
| 32 | 8 | uint64 LE | free_page_head (page ID or 0) |
| 40 | 4056 | bytes | reserved, all zero |

Both list heads are zero in an empty dictionary. If both are
nonzero, they must differ. The record length must satisfy the same
bounds as the fixed-length data header; every nonzero page ID must
denote a whole page whose end offset fits in off_t. Validation of
actual file size, page type, data-file pairing, list membership and
cycles belongs to subsequent file and allocator tasks.

The codec has no file I/O. It accepts unaligned buffers and ignores
bytes beyond the dictionary page. Encode writes exactly one page.
Outputs are unchanged on failure. A short input, unexpected page
size, reserved byte, zero length or aliased nonzero head is EIO;
wrong magic is EINVAL; unsupported version is ENOTSUP; an
unrepresentable length or page extent is EOVERFLOW.

### Subsequent allocation decisions

Free-record list pages are a persistent stack of record IDs in
chained pages. The reviewed proposal uses a 16-byte prefix
(4-byte type, 4-byte count and 8-byte next page) with 510
eight-byte record IDs per page. Return emptied pages to the free
index-page list. Exact node encodings and lifecycle, file naming,
data/index association and recovery rules must be settled before
those stages. No node codec or allocator is implemented here.

**Evidence:** check_idx_header() verifies independent exact-byte
fixtures, zero and nonzero heads, 64-bit values, unaligned buffers,
all truncated lengths, incorrect magic/version/page size, reserved
bytes, invalid lengths and aliased/overflowing heads. Encode/decode
failure tests verify unchanged outputs. Existing data header tests
also pass after extracting the shared endian helpers.

## ISAM-03: Index file lifecycle (0030b)

The private index file functions implement exclusive creation with
an empty dictionary, opening in read/write or read-only mode, and
metadata validation through io_ops. The caller supplies the exact
path and closes a successfully opened descriptor with isam_io_close.
No separate index ADT or redundant close wrapper is required.

Opening validates the dictionary, requires at least one complete
4096-byte page and rejects a partial final page. The number of
pages includes the dictionary. Each list head must be less than
that count (zero still means an empty list). Failure leaves
outputs unchanged and closes any descriptor acquired by open.
Creation attempts to unlink a newly created file after a write
or close error, preserving the original error even if cleanup
fails. Existing files are never truncated by create.

This implements the dictionary lifecycle already approved for
HI-ALLOC-003 and HI-IDX-001. There is no change to IDX-DICT-1.
No page contents, list membership, pair identity, record-length
agreement with a data file or recovery semantics are checked yet.
The public data-file API and bcheck are unchanged. Component
naming and association remain open; create/open do not imply
atomicity or power-loss durability.

**Evidence:** check_idx_lifecycle() verifies exclusive creation,
exact bytes, both open modes, metadata from a multi-page fixture,
out-of-range heads, short/partial files, corrupted magic, missing
files, failed metadata I/O, cleanup and unchanged failure outputs.

## ISAM-03: Reuse of index pages (0030c)

C-ISAM 7.2, pp. 2-23/24 and D-2, describes chained blocks of
available block numbers, consumed before extending the file.
See CIS72-FREE-NODE for the ambiguities on D-6. Packing IDs can
improve locality. Link direction, LIFO order, tags and transitions
below are Highlander choices. No assumption about cache hits is
required for correctness.

### IDX-FREE-1

Page 0 and IDX-DICT-1 are unchanged. All fields are unsigned LE.
A page returned to its caller is entirely zero. Types 1 and 2
are reserved for the allocator. Other page types belong to callers.

| Offset | Width | List page | Listed free page |
| ------ | ----- | --------- | ---------------- |
| 0 | 4 | 1 | 2 |
| 4 | 4 | count, 0..510 | slot, 0..509 |
| 8 | 8 | next list page or 0 | owning list page |
| 16 | 4080 | count nonzero u64 IDs, then zeros | zeros |

The first page freed becomes the head with count zero. If full,
start a new head in the page being freed and link to the old head.
Otherwise scrub the released page, mark it with its owner and
array position, then push its ID. The marker costs an extra read
on reuse but lets us check the selected ID before overwriting it.
Only the head may have spare capacity. Never list a list page
in its own array. When the count is zero, pop the head itself.
Thus one full block represents 511 reusable pages including itself.
Append only with a null head. No allocation requires growing the
file to store a free-list node.

The caller serializes operations and releases only detached pages.
Check the head, its direct references and the selected marker
before use. Check a successor before promoting it. Full traversal,
cycle detection and cross-checks against live trees belong to
0030f. The allocator cannot establish that a caller owns a page.

Publish a release after writing the released page. Unlink an
allocation before clearing it. On failure the output ID is unchanged.
A failed write can leave torn metadata, a partial append or an
orphan. Stop using that file until checked and repaired or restored.
No rollback, concurrency or crash safety is implied. No persistent
cache, public API or data-record allocation changes in this step.

**Evidence:** check_idx_pages() crosses a list boundary, reopens,
drains 512 pages in reverse order and checks exact bytes and file
growth. It exercises invalid references, double release, short
writes, offset overflow, read failures and failed writes before
and after metadata changes.

## ISAM-03: Free data-record stack (0030d)

C-ISAM 7.2 describes deleted-slot reuse (1-37) and a distinct
dictionary reference (D-2). D-6 distinguishes the two list kinds
but leaves the links and entry encoding unclear. See CIS72-FREE-NODE.
We reuse the chained list layout to keep metadata access local and
memory bounded. LIFO and the following representation are our own.

### IDX-RECORD-1

| Offset | Bytes | Unsigned little-endian value |
| ------ | ----- | ---------------------------- |
| 0 | 4 | Type 3 (free record IDs) |
| 4 | 4 | Count 1..510, full except possibly at the head |
| 8 | 8 | Next index page or zero |
| 16 | 4080 | Count record IDs in 1..nslots, then zeros |

The caller serializes access, supplies the data file slot count and
pushes each newly deleted ID once. Record numbers and index page
numbers are independent. Check the current page and its link, the
incoming ID against that page, and the selected ID for duplicates
on that page. Check a successor before promoting it. Full duplicate
and cycle checks belong to 0030f. The caller must check slot state
before reuse (0030e). No data file or public API changes here.

Push into the head if possible. Otherwise allocate via IDX-FREE-1,
refresh the dictionary to preserve free_page_head, write the new
page, then publish it. Pop removes and clears the last entry.
On removing the last ID, publish the next head before releasing the
detached page. A successful empty pop returns ID 0 without writing.
Only publish an output ID after the entire operation succeeds.
I/O failure after mutation can lose an ID or page or leave a torn
write. Stop and check or restore the file. No retry or crash
recovery guarantee exists.

**Evidence:** isam_stack_test.c checks independently constructed
bytes, multi-page recycling across reopen, 10,000 deterministic
mixed operations against an in-memory stack, damaged pages and
I/O faults. Each fault run restores a clean image and fails one
callback in sequence including partial transfers. It checks errno,
unchanged output, and unchanged bytes before the first write.

## ISAM-03: Fixed stack tops (0051k7a, HI-IDX-006)

Implemented in 0051k7b. These rules supersede IDX-DICT-2,
IDX-RECORD-1 and IDX-FREE-1, including earlier tree examples
that use pages 1 and 2 as dynamic pages.

C-ISAM 7.2 reuses deleted slots (1-37) and consumes free index
blocks before extending the file (2-22 to 2-24, Free Block List).
The dictionary (D-2) points to separate lists. The Free-List Node
table (D-6) distinguishes data and index lists. The manual leaves
empty-list retention, ordering and marker ownership unspecified.
Chaining likely kept working memory bounded as files grew.

Keep LIFO and chaining. In the 0051k6 single-worker profile, two
inserts repeatedly drain the two slots freed by two deletes. The
old design returns the record-list page to the page allocator and
immediately needs it back. Spend 8 KiB per table to keep both tops
at known addresses. Neither stack needs to update the dictionary.

### IDX-DICT-3

Keep the 4096-byte pages and unsigned little-endian fields. Set
the version at offset 8 to 3. Reserve bytes 24 through 39 as zero
in place of both heads. Keep all other IDX-DICT-2 offsets, including
the 64 roots at offset 40. Reject earlier versions. No migration.
The .dat format and public API stay unchanged.

Create page 0 (dictionary), page 1 (RECORDS) and page 2 (LIST).
Both tops start with count and next zero. Never release these pages
or use them as roots, children, list links or free page IDs. Page 3
is the first dynamic page. Record numbers still start at 1.

### IDX-RECORD-2 and IDX-FREE-2

Keep the 16-byte prefix and 510 unsigned 64-bit entries. Clear
unused bytes. Only a permanent top may contain fewer than 510 IDs.

| Offset | Bytes | RECORDS or LIST | LISTED |
| ------ | ----- | --------------- | ------ |
| 0 | 4 | RECORDS (3) or LIST (1) | 2 |
| 4 | 4 | Count, 0 through 510 | Zero-based slot |
| 8 | 8 | Next page or zero | Containing LIST's next value |
| 16 | 4080 | IDs followed by zeros | Zeros |

Push at count and pop from count minus one. On a full top, copy
its entire image to a dynamic page before publishing the new top.
On promotion, validate a full successor of the expected type and
copy it back before reusing its storage. Keep the two cases distinct.

1. For records, allocate the overflow page from the page stack.
   Start the new top with the incoming record ID and link to the
   copy. When removing the last ID with a successor, promote that
   successor and release its detached page. Otherwise retain the
   empty top. Empty peek and pop return zero without writing.
2. For pages, the incoming free page itself holds the overflow copy.
   The new top has count zero and links to that copy. A zero count
   with a link means the next allocation promotes the successor and
   returns its former page, cleared. Append only when both fields
   are zero. Never allocate a page to store a free page.

On ordinary page release, scrub the page and write LISTED before
publishing its ID. On reuse, check type, slot, next and zero fill
before removing the ID, then clear the page before returning it.
In a valid chain each next value occurs once, including zero.
Moving a full group preserves its next and all slot numbers. This
avoids rewriting 510 markers when the physical owner changes.

The marker checks one selection. An empty top has no marker to
verify its link. A link that skips a full group can leave pages
unreachable. Keep complete ownership checks in bcheck. Retain the
existing serialized access and I/O error rules. No crash atomicity
is implied by write order.

## ISAM-03: Paired files and slot reuse (0030e)

C-ISAM 7.2 pp. 1-14/15 and 8-45 use one base name for the data
and index components. Adopt this convention and the reuse rule
on 1-37. Keep the separate create/open calls and POSIX path rules.
Append .dat and .idx literally. Existing callers must drop the
physical suffix. Both version 1 layouts remain unchanged.

Use exclusive create for each component. On failure attempt to
remove only files created by this call, preserving the first error.
Open validates both headers and geometries and compares record
lengths. A missing component fails with ENOENT. Never rebuild on
open. A common base name and matching record lengths cannot detect
a swapped compatible index or stale backup. No shared ID is stored.
isam_check and bcheck still take a physical data path until 0030f.

With exclusive access, mark deleted, then push the ID. Peek before
pop and verify state 0 so a bogus entry cannot consume a live slot.
Recheck the returned ID, fill the payload, then mark live. Append
only on an empty stack. Retain the existing append order so a
partial append leaves detectable bad geometry.
A failed operation may lose a free slot, partially overwrite data
or leave inconsistent files. No rollback or crash safety. Stop
using a pair after a failed mutation and inspect or restore it.

**Evidence:** check_pair_reuse() checks missing components,
record-length mismatch, exclusive creation, reuse of 512 slots
across a page boundary and a false reference to a live record.
check_pair_failures() interrupts creation, deletion and reuse.
check_record_delete() checks a dirty 8193-byte payload tail.
check_persistence() reuses an ID after the writer process exits.

## ISAM-03: Read-only allocation check (0030f)

C-ISAM 7.2 A-5 to A-7 shows checks of both free lists and an
optional repair. See CIS72-ALLOC-004. Keep repair separate. Use
the base name for bcheck and preserve isam_check(env, path) for checking
a physical data file alone. The caller must exclude writers.

Use private, initially empty bitsets indexed from 1. Mark each
record listed and each non-dictionary page reached exactly once.
Compare the record marks to slot states and reject any unvisited
page. All non-dictionary pages in this milestone belong to the
two lists. Future tree and other node types require new traversals.
This costs ceil(nslots/8) + ceil((npages-1)/8) bytes plus fixed
overhead. No windowing. Return allocation errors without repair.

The checker stops at the first error and reports component and
context. The page and record IDs are included when available.
No shared file identity exists. A consistent but unrelated pair
can pass. Live application bytes are opaque.

Tests cover empty and partial bytes, duplicates across pages,
a cycle below the head, incorrect free-page owners and slots,
unreachable pages, record membership in both directions, short
reads, read and close failures and byte comparisons of both files.

## ISAM-03: Physical order review (0031, no new contract)

The manual distinguishes selection of an access order, positioning,
reading the current record and reporting a record number. Those
are separate effects. See REQUIREMENTS.md for the evidence and the
conflict between isread and iswrite. All cursor calls in isam_cursor.c
still return ENOSYS for valid arguments.

A physical scan can use existing fixed slot geometry and visit live
records in slot order. No additional on-disk structure is needed.
A likely benefit is that the same traversal can later supply records
to an index builder. This is a proposal, not an API commitment.

At 0031 the first schema index received ID 0. See 0032 below.
Review the current double-pointer cursor constructor against the
new/free and open/close conventions before implementing it.

A scan of an unchanged file needs only a position and direction.
Mutation raises an additional problem: deleting the current record
and reusing its slot can make a saved ID refer to a different
record. Define the behavior before exposing this case. A second
cursor, an ordinary get and an insert must each have explicit
positioning semantics. No isolation or snapshot behavior is implied.

## ISAM-03: Schema index IDs (0032)

A fixed primary number likely simplified access to the default key.
Highlander needs unambiguous selection even with only secondary keys.
Use ISAM_INDEX_PHYSICAL (0) for future physical cursors because
cursor_open takes an ID, not a key descriptor. No schema lookup
accepts zero. No cursor behavior or disk layout changes here.

isam_schema_add_primary() installs ISAM_INDEX_PRIMARY (1) explicitly.
Both roles accept either uniqueness policy. isam_schema_add_index()
allocates secondary IDs 2..64 even if the primary slot is empty.
An unused pointer at 0 permits direct lookup. Borrowed definitions
keep their IDs for the schema lifetime. Persistent numbering and
index removal remain open.

## ISAM-03: Physical cursors (0033)

Separating isstart and isread likely allowed selection without
copying payloads. Retain that benefit. Our first/last select a live
slot immediately. next/prev always move, regardless of prior get.
Use zero as no position at open and after exhaustion. First and
last follow the requested order. Skip deleted slots in either
direction. Check geometry once per move and read only state bytes.
Publish the candidate only on success or confirmed exhaustion.

Unlike isdelcurr, record_delete has no cursor argument. Each cursor
tracks a physical slot, not the identity of its occupant. A deleted
slot returns ENOENT on get but remains an anchor for movement.
Reuse is visible immediately. Inserts and updates never reposition
cursors. No snapshot spans calls. See 0051l for locking.
The file counts borrowers and refuses close
while any cursor remains open. No on-disk or locking changes.

## ISAM-03: Chapter 2 review (0037, pending decisions)

See CIS72-IDX-001 through 019 in REQUIREMENTS.md. These are
engineering hypotheses and review questions, not format decisions.

1. Fixed-prefix parts permit bounded extraction from every record.
   The schema already checks each range. Decide the total byte limit
   after accounting for entry overhead and minimum fanout. A count
   of parts alone cannot bound the space an entry needs.
2. A mixed-direction index could serve a common query in one scan.
   Define direction per part independently of cursor traversal.
   Compare in descriptor order. Reversing a cursor reverses the
   whole sequence. Test comparator equality, antisymmetry of sign
   and transitivity before relying on it for tree descent.
3. Keep logical equality distinct from physical placement. Adding a
   record ID to every comparison would hide unique-key collisions.
   Decide how equal keys span leaves and how to find the first one.
   Review locale identity, availability and comparison semantics
   before persisting any localized definition.
4. Inclusive upper bounds explain why the promoted leaf value is
   still reachable on equality. The sequential split avoids leaving
   half-empty pages behind an increasing stream. Its singleton
   result rules out assuming a universal half-full invariant.
   Empty-node reclamation alone does not specify how to repair
   ancestors. Keep boundary maintenance, root shrink and duplicates
   across splits open until tested against the reference cases.

Next review: key parts, directions and typed comparisons. Check
chapter 3 and Appendix B first. No changes to the public API,
the 4096-byte page layout or allocation policy in this patch.

## ISAM-03: Key comparison review (0038)

Read with the existing Text collation decision and the reference
cases in REQUIREMENTS.md. These are review notes, not new API or
format decisions.

1. A record is opaque to CRUD. Extracting a numeric key requires an
   interpretation of the selected bytes. Informix supplies conversion
   routines and defines the integer encoding (3-11). Our metadata
   encoding does not determine how a caller filled a C struct.
   Choose the input convention before testing signed and unsigned
   order. A native representation is convenient for direct structs
   but carries portability costs. Keep input decoding separate from
   eventual persistent key encoding. Never assume aligned addresses.
2. Treat per-part direction as an attribute of the key definition.
   Cursor direction reverses the complete order. An ascending part
   followed by a descending part must work in both traversal orders.
   Compare signs, including a callback returning INT_MIN. Negating
   an arbitrary negative result can overflow.
3. Informix ties the localized sequence to the file. A likely reason
   is to allow a single dictionary setting and a uniform check on
   reopen. Distinguish a choice of bytes versus localized text per
   part from a choice of several different locales in one file.
   A single shared localized rule is the simplest candidate. Multiple
   such rules would depart from B-9 and need separate justification.
4. The comparator address and its context are process-local. Resolve
   a persistent identity for every user of the tree, including bcheck
   and rebuild. An unavailable rule is a configuration problem.
   A changed rule can invalidate separators and uniqueness even if
   every stored byte is intact. Never substitute byte comparison.
   Decide how to report resolution failure separately from equality
   and how to handle invalid input before choosing a callback ABI.
5. Test with a deterministic local comparison function. Exercise
   different bytes of equal weight, an embedded zero, common prefixes
   and a later part breaking a tie. Machine locale installation should
   not determine test results. Keep the independent reference model
   separate from production comparison, split and traversal code.

The next isolated change is per-part ASC/DESC in the schema. It
does not require selecting a collation provider, integer byte order
or persisted node layout.

## ISAM-03: Per-part order (0039)

Use the modifier convention in 2-8 and F-2. A type alone is
ascending. Combining a type with ISAM_KEY_DESCENDING requests
descending order. Existing calls retain their meaning. Split the
modifier from the base type once when defining the part so later
extraction can use the base type directly. A cursor may traverse
the whole key in either direction without changing the definition.

The public part descriptor gains a bool. Rebuild clients and update
positional initializers if required. This is an in-memory choice.
It specifies no serialized flag bits, comparison or tree layout.

## ISAM-04: Composite key extraction (0040)

Store the sum of part lengths in the opaque definition. The schema
already restricts every range to the minimum record length. Check
addition before publishing a new part. Overlapping ranges count
each time. SIZE_MAX is a representability check, not a page limit.

Extraction borrows an index definition and two disjoint buffers.
It checks the selected ranges against the supplied byte count before
copying. The caller handles whole-record validation. No partial
result is published on error. No temporary buffer, I/O, callback or
comparison is required. The extracted bytes are an input to future
typed comparison, not a sortable encoding or persistent format.

## ISAM-04: Scalar key comparison (0041a)

C-ISAM 7.2 uses high byte first for signed integer fields (3-11).
A fixed encoding makes files portable. Highlander applications can
also supply native C records or their own serialized buffers. Keep
that choice per integer part and resolve native order when defining
the part. This avoids depending on the reader's host order later.
Persistent definitions must eventually retain the resolved choice.
The application still owns record layout, padding and serialization.

Byte keys use unsigned lexicographic order. Equal prefixes sort by
length. Numeric parts have exactly the declared width and use
two's complement for signed inputs. Load unaligned bytes with
memcpy and reverse foreign-order bytes in local storage. Compare
values without subtraction overflow. Swap operands for descending
order. No numeric conversion happens during extraction or CRUD.

The public descriptor gains byte_order. Rebuild callers and update
positional initializers. No persisted fields change. This internal
comparison accepts validated parts only. Validate future on-disk
descriptors before passing them in. Composite ordering and text
callbacks are separate milestones.

## ISAM-04: Composite comparison (0041b)

Use the concatenated bytes produced by 0040. Check both lengths
before examining even the first part. An unequal prefix cannot
hide a truncated key. Advance by part length, ignoring the original
record offsets. Stop at the first difference and use the direction
already applied by the scalar comparator. Do not break logical ties
with a record ID. Duplicate placement belongs to 0042.

Keep separate input lengths and a status return for the future
text comparator. Current definitions have fixed widths. Partial
search semantics and logical text lengths remain separate decisions.

## ISAM-04: Text comparison (0041c)

C-ISAM 7.2 distinguishes byte order from localized order (B-7 to
B-10). See CIS72-GLS-002/004 for file scope and lookup failures.
An explicit callback lets us test ordering without changing process
locale. The caller supplies two byte counts. No terminator, trimming
or padding is implied. The context is borrowed and may be NULL.
Require a consistent ordering for the lifetime of the index.

Call in the original operand order, normalize the sign, then apply
direction. Never fall back to byte order on failure. This private
primitive does not decide how fixed fields encode logical lengths,
how a schema binds a rule, or which identifiers survive a reopen.

## ISAM-04: Duplicate keys and seek boundaries (0042r2)

See CIS72-DUP-001 and HI-KEY-008. This is the agreed observable
contract. No change to the API, file format or current cursor code.

### Equality and placement

1. Compare the complete logical key as in 0041b. A text tie advances
   to the next part even when the bytes differ. Never break that tie
   with the raw bytes. Apply DESC per part before moving on.
2. Only after all parts tie, order entries by ascending record ID.
   The ID already identifies the slot. This avoids an extra insertion
   counter and gives a deterministic rebuild from live slots. Reuse
   can put a new record before older ones. Reverse traversal reverses
   the entire sequence, including the ID order.
3. For a unique index, check logical equality before considering ID
   order. An update may retain its own key. Reject a collision with
   another ID with EEXIST, including during index creation. Check all
   affected unique indexes before changing records or index entries.
   A failed build must not publish a partial index.
4. Remove exactly the old (key, ID) pair before erasing the old data
   or recycling its slot. An identical live pair repeated in a tree
   is a consistency error even where duplicates are permitted.

### Full-key seeks

Use index order for the predicates. Cursor direction controls
subsequent traversal only. Let L be the first entry whose logical
key is at least the target and U the first strictly greater entry.
Either boundary may be one past the end. No synthetic ID is needed.

| Seek | Position |
| --- | --- |
| EQ | L if present and equal |
| GE | L |
| GT | U |
| LT | Predecessor of L |
| LE | Predecessor of U |

A missing position gives ENOENT and clears the cursor. An I/O or
comparison failure preserves the old position and the original errno.
With inclusive child maxima, descend to the first maximum >= target
for L and > target for U, comparing logical keys only. Consider the
unkeyed final child if no bound qualifies. Confirm at the leaf.
Allow predecessor and successor steps to cross a page or subtree
boundary. A separator alone cannot establish equality. See
BTREE-1 for separator encoding.

### Acceptance cases for HI-KEY-008

1. In ascending index order, use three leaves with entries
   [(10,8), (20,2)], [(20,5), (20,9)], [(20,12), (30,4)].
   The first two child maxima both have logical key 20. Repeat with
   the middle and last leaves in different subtrees. Expected record
   IDs follow. A dash means no match.

   | Target | EQ | GE | GT | LT | LE |
   | --- | --- | --- | --- | --- | --- |
   | 5  | - | 8 | 8 | - | - |
   | 10 | 8 | 8 | 2 | - | 8 |
   | 15 | - | 2 | 2 | 8 | 8 |
   | 20 | 2 | 2 | 4 | 8 | 12 |
   | 25 | - | 4 | 4 | 12 | 12 |
   | 30 | 4 | 4 | - | 12 | 4 |
   | 35 | - | - | - | 4 | 4 |

2. Repeat every seek with both cursor directions. After EQ(20),
   next returns ID 5 forward and ID 8 backward. Repeat on an empty
   tree and a tree containing only the four 20s. For the latter,
   GT(20) and LT(20) miss. LE(20) returns 12.
3. Delete ID 5, then 2. EQ(20) now returns 9. Reinsert key 20
   into slot 2. Its run is now 2, 9, 12. Check after reopen and
   rebuild. Separately delete the entire run and seek 20 again.
4. With a test rule equating A and a, index (text ASC, number DESC).
   Insert (A,2), (a,2), (a,3) under distinct IDs. The third sorts
   first. Only the first two tie. Under UNIQUE reject the second,
   allow a spelling-only update of the first and reject changing
   the third number to 2. Verify the original record and all indexes.
5. Force a comparator failure while probing a later unique index.
   Verify the original error and unchanged state. Repeat during a
   seek from a positioned cursor and verify its old record ID.

## ISAM-04: Application identity and index erasure (0042r2)

Physical record IDs remain one-based, reusable addresses. Cursor
traversal still visits slots. A foreign reference should store an
application key protected by a unique index. Allocate it separately
from insertion. Never infer the next number from the live records,
the slot count or the largest surviving key. Gaps are acceptable.
Restoring an older backup requires accounting for IDs issued after
that backup before serving the same external identity namespace.

For HI-ERASE-001, capture all old keys before marking the slot deleted.
Remove the exact entries, repair ancestor bounds and scrub vacated
ranges before allowing slot reuse. Order dependent
deletes while the parent keys are still available. Zero unused page
bytes before publication. Releasing a page may retain free-list
metadata only. This is a requirement for future index writes.

### DAT-HEADER-2 (0042r2)

Supersedes DAT-HEADER-1 for development files. Only data version 2
is accepted. Recreate disposable fixtures. No upgrade in place.
Keep the 128-byte header, lengths, slot layout and .idx v1. Unlike
the dictionary in C-ISAM D-2, keep the counter with the data so
an index rebuild cannot reset it. Encode integers little endian.

| Offset | Width | Change from v1 |
| --- | --- | --- |
| 8 | 4 | Data version 2 |
| 40 | 8 | Last reserved application number, initially zero |
| 48 | 8 | Same value, reject mismatch with EIO |
| 56 | 72 | Still reserved, zero |

Read and validate the header on each request. Callers serialize
all access across handles and processes as for CRUD. Write both
copies together through exact I/O and sync before returning an ID.
Matching copies detect neither a stale whole header nor identical
corruption. This check detects inconsistent copies, not power loss
or media failure. On I/O failure stop and verify storage. An ID
may be consumed even on failure. Never derive repairs from live keys.
Future WAL must redo advances without undoing them on rollback.

## ISAM-04: Fixed index definitions (0043a)

### Recovery boundary

C-ISAM 7.2 (October 2001), D-2 and D-4, places the first description
pointer in the index dictionary. Chained description nodes carry
root references and compact part descriptions. This likely saves
space on small nodes. Page 6-11 assumes knowledge of descriptions
and dictionary information when recreating fixed-record indexes.
Variable payloads in .idx can be lost with the file. A-3 describes
rebuilding from data records when index entries are damaged.

Highlander keeps authoritative definitions in .dat. A closed,
consistent fixed-record file must suffice to reconstruct .idx.
Future variable records also require .var. No payload or sole
reference to it may depend on .idx. Rebuilding may change the
shape of trees and the order of free slots. Preserve live IDs,
application ID state, duplicate order and all index definitions.
Future localized keys require the matching comparison rules.
Missing components still fail open with ENOENT. Rebuild will be
an explicit offline operation. This decision gives no crash or
concurrent rebuild guarantees.

### Planned file integration

Reserve bytes 0 through 32767 of .dat. Keep the first 128 bytes
for the file header. Slot ID i starts at 128 + (i - 1) * 416.
Slots end at 26752 exclusive. Reserve the final 6016 bytes as
zero. Record 1 starts at 32768. Fixed positions permit adding
and dropping definitions without moving records or allocating
description pages. The cost is a 32 KiB prefix even without keys.
Store 64 uint64 root page IDs in the .idx dictionary, zero for
no tree. A root change need not rewrite a definition.

Physical selector 0 has no slot. Slot 1 is the optional primary.
Slots 2 through 64 retain their IDs across gaps. Accept complete
schemas at creation, including secondaries without a primary.
C-ISAM adds secondaries separately under exclusive access (2-8
through 2-11). An empty newly created file has no records to scan.
Defer changes on populated files. Refuse mutations that require
unimplemented index maintenance with ENOTSUP.

At 0043a only the buffer codec was implemented. DAT-HEADER-2 and
IDX-DICT-1 were still in use. See 0043b below for the new prefix.
Replace development formats directly. No migration or fallback.

### DEF-1 (HI-DEF-001)

One 416-byte slot, unsigned little-endian fields. All zero means
absent. Otherwise check the ID against the slot to catch misplaced
definitions. Store the duplicate policy once per index, avoiding
C-ISAM's packed length bit. No root, compression or callback here.

| Offset | Bytes | Field |
| --- | --- | --- |
| 0 | 4 | ID 1..64 |
| 4 | 4 | Unique 1 or duplicates 2 |
| 8 | 4 | Part count 1..16 |
| 12 | 20 | Zero |
| 32 | 384 | Sixteen 24-byte parts in comparison order |

| Part offset | Bytes | Field |
| --- | --- | --- |
| 0 | 8 | Zero-based record offset |
| 8 | 8 | Positive length in bytes |
| 16 | 4 | Bytes 1, unsigned 2 or signed 3 |
| 20 | 1 | Bytes 0, big endian 0x10 or little endian 0x20 |
| 21 | 1 | Ascending 0 or descending 1 |
| 22 | 2 | Zero |

Unused parts are all zero. Integer lengths are 1, 2, 4 or 8.
Persist resolved order even for one-byte integers. Every part must
fit the shortest allowed record. Derive the combined length with
checked addition. Tree capacity limits belong to 0044.

## ISAM-04: DAT-HEADER-3 and data prefix (0043b)

C-ISAM 7.2 (October 2001), 1-37 and D-7, stores consecutive
fixed-width slots with the length in the index dictionary. See
CIS72-DAT-FIXED. A constant stride permits direct addressing.
Keep our state byte first and the authoritative length in .dat
for independent recovery. Reserve the full DEF-1 area now so
adding a definition cannot move existing records.

| Offset | Bytes | Meaning |
| --- | --- | --- |
| 0 | 128 | DAT-HEADER-2 fields with version 3 at byte 8 |
| 128 | 26624 | 64 DEF-1 slots, all absent in 0043b |
| 26752 | 6016 | Reserved, all zero |
| 32768 | variable | Zero or more complete fixed slots |

The uint32 LE at 12 remains 128. The version determines the prefix
length. Other versions return ENOTSUP. No compatibility reader.
Record i starts at 32768 + (i - 1) * (record_len + 1). Subtract
32768 before counting slots. Keep the checked arithmetic and slot
states. An exclusive create writes the header and the final zero
byte of the prefix. POSIX reads the intervening gap as zeros.
No physical sparsity guarantee is required. Open and both checkers
validate the complete prefix. Updating IDs still touches only the
header. The index dictionary format is unchanged.

## ISAM-04: Persistent schema at creation (0043c)

Implement the 0043a creation decision. See C-ISAM 7.2, 2-8 to
2-12 and D-4, CIS72-IDX-005/006 and DEF-1. A newly created file
has no existing records to index. Accept primary and secondary
definitions together. Keep physical access separate from the
optional primary. An occupied slot with zero parts is incomplete.

DAT-HEADER-3 now uses the reserved DEF-1 slots. Write only present
definitions to the new file. The final zero still extends the
prefix to 32768. All 6016 trailing bytes remain reserved. No
change to IDX-DICT-1. No tree exists or needs a root yet.

Open and both read-only checkers decode every slot by its ID.
The open handle owns the reconstructed schema until close.
Checkers discard their temporary schema. Structural validation
cannot detect a change into another valid schema, including
erasure of a whole definition to zeros.

Until index maintenance exists, reject record mutations before
any I/O if any definition is present. Physical reads and the
independent application counter do not change index entries.
Changing definitions on an open file is unsupported.

## ISAM-04: Schema discovery (0043d)

C-ISAM 7.2, 2-12 to 2-13, Figures 2-7 and 2-8, uses isindexinfo
with selector zero for dictionary information and positive numbers
for key descriptions. This lets a caller discover a file without
retaining its creation arguments. See CIS72-ID-001 and CIS72-IDX-007.

Return a borrowed const schema from the open file. Open already
decoded it. Reuse the schema getters without a second description
format, allocation, I/O or global state. Enumerate IDs 1 through
ISAM_MAX_INDEXES and skip NULL entries. A gap does not end the list.
Physical selector zero remains outside the schema. Runtime record
counts and tree statistics are outside this interface.

The open handle owns the schema and its nested definitions and
parts. EBUSY on close keeps them valid. Any close that leaves the
handle closed ends all borrows, including on a backend close error.

## BTREE-1 — fixed-width index nodes (0044b)

The codec operates on memory buffers only (0044c). No change to
existing files, DEF-1 or the public API.
Tree pages are derived from live records and their definitions.
Introduce root storage and checker support before publishing any
such pages. No conversion of earlier development formats is planned.

C-ISAM 7.2, Figure 2-9 and pp. 2-14 to 2-17, describes inclusive
bounds and an optional final child. D-6 gives the tree number and
level but leaves internal pointer encoding unclear. See
CIS72-BTREE-NODE for the original fields. Compression likely helped
fit more keys per block. Fixed widths give direct entry offsets and
a single capacity per level type without decoding adjacent keys.

### Page layout

Use a 4096-byte .idx page. All integer fields are little-endian.
Copy extracted keys verbatim. Fields may be unaligned.

| Offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | Page kind 4 (1 to 3 are allocator pages) |
| 4 | 2 | Entry count n |
| 6 | 1 | Schema index ID, 1 through 64 |
| 7 | 1 | Level, zero for a leaf |
| 8 | 8 | Final child page ID, zero on leaves only |
| 16 | 4080 | n packed entries followed by zero bytes |

Let k be the sum of the part lengths in the definition. Each row
below starts at offset 16 + i * stride for 0 <= i < n. Every ID
occupies eight bytes and is nonzero. Child IDs address .idx pages.
Record IDs address physical slots.

| Node | Fields in order | Stride |
| --- | --- | ---: |
| Leaf, either policy | key, record ID | k + 8 |
| Internal, unique | key, child ID | k + 8 |
| Internal, duplicates | key, record ID of maximum, child ID | k + 16 |

Capacity is floor(4080 / stride). An internal node has n + 1
children. Omitting the redundant record ID for unique separators
keeps 256 children for an eight-byte key instead of 171.

| k | Leaf entries | Unique children | Duplicate children |
| ---: | ---: | ---: | ---: |
| 8 | 255 | 256 | 171 |
| 32 | 102 | 103 | 86 |
| 120 | 31 | 32 | 31 |
| 240 | 16 | 17 | 16 |

The tree limit is 1 through 240 bytes.
The AF251 variant on F-3
pairs 240 bytes with our existing 16-part limit (CIS72-IDX-004).
Even the widest duplicate node can branch 16 ways. Check k before
adding field widths. Reject larger keys before building any tree
or modifying files. Never truncate. A longer DEF-1 description
alone does not indicate corruption.

### Routing and removal

1. Each separator is an exact copy of the maximum of its child
   subtree in index order. The final child has no separator. Making
   it mandatory gives every internal node the same pointer rule.
   A split promotes the left subtree maximum. Its leaf entry stays
   in place. In an internal split the last child on the left becomes
   unkeyed there, with its bound now in the parent.
2. Compare keys by definition. Break duplicate ties by ascending
   record ID (HI-KEY-008). Descend to the first bound at least as
   large as the search pair, otherwise take the final child. For
   unique indexes compare keys alone. For logical seeks use L and U
   from Full-key seeks above, ignoring separator IDs.
3. For leaves [(10,8), (20,2)], [(20,5), (20,9)], [(20,12), (30,4)]
   the bounds are (20,2) and (20,9). EQ 20 starts in the first leaf,
   GT 20 in the third. Delete (20,9) in the second leaf and replace
   its bound with (20,5). Delete (20,5) and remove that child and
   bound. The final leaf still contains (20,12).
4. Whenever a subtree maximum changes, follow final-child edges
   upward until the first bounded edge. Replace that bound, even
   if the logical key still compares equal. Stop at the root if
   there is no such edge. This also removes stale key bytes.
5. Remove an empty leaf. When removing the final child, make its
   predecessor the new final child and drop its old bound.
   Remove a childless parent recursively. With one child and zero
   bounds, retain a non-root parent to keep all leaves at equal
   depth. Contract a one-child root repeatedly. Root ID zero means
   an empty tree. No minimum fill or general merge (2-22, 2-24).
6. Zero vacated bytes on every rewrite. Unlink retired pages before
   returning them to IDX-FREE-1. Preserve only allocator metadata
   and reuse free pages before growing the file (HI-ERASE-001).

### Acceptance cases

1. In 0044c compare literal bytes for all three entry layouts at
   aligned and unaligned addresses. Include odd k, 240 and 241,
   exact capacity and one too many. Reject short buffers, wrong
   kind or index, invalid count, zero entry IDs, inconsistent final
   child and dirty slack in release as well as debug. Accept a
   one-child internal page locally. Reject an empty stored leaf.
2. At tree integration check root shape, child levels and ownership,
   strict ordering, exact maxima, record references and allocation
   independently in bcheck. Corrupt one property per disposable copy.
   A page alone cannot prove any child's maximum.
3. Repeat the duplicate example across subtrees. Remove the final
   child of a three-child parent, then a second child. Exercise both
   root and non-root cases. Delete through an empty tree, reopen,
   inspect erased bytes and verify page reuse on reinsertion.

### In-memory codec (0044c)

Decode borrows key bytes from the input page. Keep that page intact
until the last use of the node. Encode into a separate buffer. The
caller supplies the node and both buffers. Neither operation allocates.
A node has room for 453 entry descriptors (4080 / 9 rounded down).
Only the first count descriptors are live. Absent ID fields are zero.

Both operations leave output unchanged on failure. An empty definition
gives EINVAL and a key longer than 240 bytes gives E2BIG. Encode
reports ENOBUFS for a short destination, ENOSPC for too many entries
and EINVAL for inconsistent IDs or an empty leaf. Decode reports EIO
for a short or malformed page. It checks local structure only. Order,
references, root shape and file geometry require separate checks.

### Single leaf operations (0045)

C-ISAM 7.2 Figure 2-9 and pp. 2-15 to 2-17 put record references
at level zero. Ordered entries permit binary search. Use HI-KEY-008
for ties, which the manual leaves open. The library owns index
maintenance (HI-IDX-004). These helpers are private and work on
one leaf without I/O or splitting.

Check strict order after structural decode and before using a leaf.
Insert borrows a full extracted key for the lifetime of the entry.
Reject an existing unique key or duplicate pair with EEXIST before
reporting ENOSPC. Delete requires the matching record ID even for
a unique key. A miss gives ENOENT. Failures leave the leaf intact.
An empty working leaf is valid in memory only. The caller owns key
storage and must keep live bytes unchanged until re-encoding.
The tree and checker must later verify one reference per live slot
across all leaves. The codec clears vacated page bytes on rewrite.

Test the 0042 sequence in one leaf, delete and reuse a low ID,
and compare mixed operations with independently sorted records.
Check malformed order, full leaves, failure preservation and the
encoded page after deletion. Split boundaries remain tree tests.

### Routing in one internal node (0046)

C-ISAM 7.2, Figure 2-9 and pp. 2-15 to 2-17, sends equality to
the bounded child (CIS72-IDX-009). This lets a parent direct a
search without reading its children. BTREE-1 always has a final
child. Use it when no separator qualifies, even with zero bounds.

Check strict entry order after decoding. Reuse the leaf comparison
and binary search. For a specific record use the first bound at
least as large as the pair, ignoring ID for a unique index. For
logical L and U compare keys alone. Equality can span several
children, so continue left for L or right for U on an equal key.
Only a leaf can confirm a match. A local check cannot verify a
child's actual maximum, ownership or level.

Test (20,2) and (20,9) as the two bounds from HI-KEY-008. L(20)
selects the first child, (20,9) the second and U(20) the final
child. Compare routing with a linear scan, including repeated
bounds, descending parts, wide IDs and malformed separator order.

### Read-only tree lookup (0047)

C-ISAM 7.2 pp. 2-15 to 2-17 (Figure 2-9) follows inclusive bounds
to a leaf. See CIS72-IDX-009, CIS72-DUP-001 and HI-KEY-008 for
logical seeks. With exact child maxima, L or U leads directly to
the first qualifying leaf entry if one exists. Confirm EQ there.

For LT and LE take the predecessor of L and U respectively. When
descending past a child, remember the immediately preceding child
and its level. A deeper candidate replaces the old one. If the leaf
position is zero, descend through the remembered subtree's final
children to its last leaf. This works across parents without sibling
links, recursion or a stack. Test gaps immediately after a maximum,
including equal keys in several leaves and a one-child parent.

Use one page buffer and one decoded node. The caller supplies a
stable schema, root and page count including page zero. No roots
are published yet. Reject out-of-range references before reading,
check the index, local order and a one-level decrease on each edge.
An internal root needs a separator. These path checks cannot prove
global ownership, exact maxima or record liveness. Test malformed
pages and inject failures on both descents. Only success publishes
a record ID. ENOENT means no match, including an empty tree.

### Insert into an existing non-full leaf (0048)

C-ISAM 7.2 pp. 2-15 to 2-19, Figures 2-9 and 2-10, places
record references at level zero and promotes a boundary on split.
See CIS72-IDX-008 through 010 and HI-KEY-008. The following write
set follows from BTREE-1, not a claim about Informix I/O.

In a valid tree, routing into a bounded child implies the new entry
is at most its existing maximum. Its maximum cannot change. Only a
final child can grow past the local bounds, and it has no separator.
This holds at each level. Without a split only the leaf needs writing.

Use pair routing and the same path checks as lookup. Encode into
a second buffer because decoded keys borrow the first page. Check
for a collision before reporting a full leaf. No write on either
error. Root zero needs allocation (ENOTSUP for now). Leave splitting
(ENOSPC), allocation and root growth to 0049. No dictionary changes.
The private operation assumes a stable tree and an unused record
reference supplied by the caller. It does not sync or roll back.
A failed write may leave a partial page. Do not publish indexed CRUD.

Compare all leaves with a sorted model after each insert, including
reused low IDs and descending order. Check unaffected page bytes,
reopen a disposable page image and inject read and write failures.

### Median leaf split (0049a)

C-ISAM 7.2 pp. 2-18 to 2-19, Figure 2-10, includes the incoming
entry when choosing the median. The original leaf retains the lower
entries including the promoted key. A balanced split leaves room on
both sides for random inserts. Sequential splitting belongs to 0050.

The caller decides when to split. The private operation accepts a
checked nonempty leaf so the four-entry example needs no alternate
page format. For n old entries keep ceil((n + 1) / 2) on the left.
The last left entry supplies the inclusive separator. Its record
stays in the leaf. Use its ID in the parent only for duplicate keys.

Locate the new pair before changing either output. Move the upper
suffix to the right leaf, allowing for the incoming entry's side.
Insert into that side at the known position. No temporary overflow
slot or third node is needed. Both leaves borrow their key bytes
from the original storage and the incoming key. Keep these bytes
alive until both pages and the separator have been copied.

Test every insertion position at physical capacity, including runs
of equal keys. A one-byte unique key runs out of distinct values
before filling a page. Check collision rejection without mutation,
the two encoded pages and the exact 89 boundary in Figure 2-10.
Tree insertion still returns ENOSPC when a split is needed.

### Internal insertion and median split (0049b)

C-ISAM 7.2 pp. 2-18 to 2-19, Figure 2-10, includes the incoming
key when choosing the median. A promotion can split the parent.
The pointer moves below follow from BTREE-1 and CIS72-IDX-009.
They are local decisions where D-6 leaves internal encoding open.

Use the position of the child that split. Its old page remains
on the left. Insert the left maximum with that page ID. The new
right child inherits the old bound or the unkeyed final position.
Check the old child ID and both neighboring bounds before mutation.
An inconsistent promotion indicates a broken path (EIO). A full
parent needs a split (ENOSPC). Neither error changes the node.

With n original separators, promote entry floor(n / 2) in the
expanded zero-based sequence. This balances the n + 2 children,
giving the left side the extra child on an odd total. The promoted
entry's child becomes the left final child. Return the borrowed key
and duplicate ID with child ID zero. The caller supplies the left
parent page ID at the next level. Keep all backing key bytes alive.
No allocation, path traversal or page writes occur here.

Test every insertion position, including a new median and a split
of the final child. Compare both output sequences and all child IDs
against the expanded sequence. Check routing after codec round trips.

### Split propagation (0049c)

C-ISAM 7.2 pp. 2-18 to 2-19 (Figure 2-10) promotes a separator
until a parent accepts it or the root splits. This confines changes
to one path and its new siblings. The manual leaves path storage
open. Save the page ID and child position by level. The one-byte
level bounds the path at 256 entries. No parent links are needed.

Under exclusive caller control, descend to the full leaf. The
lowest ancestor with room determines the number of splits. If
all levels split, a new root will be needed. Reject growth past
level 255. Check for a collision before planning any allocation.

Process one level at a time, rereading its page and checking the
saved child before using its position. Supply a fresh sibling ID
at each splitting level. Encode both halves before reusing the
read buffer. Copy the promoted key because it can refer to that
buffer or to the previous promotion. When a parent has room, emit
just that parent and stop. A split of the root leaves a pending
separator for the caller. This step neither allocates nor writes.

Compare the resulting sequence with the original plus the new
entry. Check first, middle and final child positions, repeated
keys, a full root, an absorbing parent and failures on both passes.
Root publication and durable changes remain separate work.

### Read-only tree validation (0049d1)

C-ISAM 7.2 describes index levels and inclusive bounds in Figure
2-9 (2-14 through 2-16) and bcheck -i on A-3. Checking against
records can reveal lost entries even in a well-formed tree. The
manual does not prescribe a traversal or memory layout for bcheck.

Walk a stable BTREE-1 tree in child order. Claim each page once
in the caller's ownership set (CIS72-IDX-013). Require each child
to be one level lower before descending further. The one-byte
level limits recursion to 256 nodes, even on damaged input.
Share one decoded node and one page buffer. Copy the last leaf
key and ID because decoded keys borrow page bytes. Reread the
parent after each bounded child to check its exact maximum and
find the next child. This trades reads for bounded stack use.
The final child needs no return to its parent.

Test zero and leaf roots, both key directions, duplicate ties,
split results and maximum depth. Reject repeated pages, bad
levels, out-of-range IDs, incorrect separators and overlapping
leaf ranges. Exercise short reads and fail each read in turn.
Dictionary integration and orphan detection belong to 0049d2.
Record liveness, coverage and key extraction belong to 0053.

### IDX-DICT-2 (0049d2)

C-ISAM 7.2 points from the dictionary to key descriptions (D-2)
and stores a four-byte root number per key there (D-4). A root
split creates a new root (2-18/19, Figure 2-10). Keeping the
pointer with its description likely simplified locating each tree.
The manual does not specify a root update protocol or empty sentinel.

Keep movable roots. DEF-1 in .dat is authoritative for rebuild.
Root IDs are derived state and belong in .idx. With 64 fixed slots
they fit on page zero without an extra read or description pages.

| Offset | Bytes | Contents |
| ------ | ----- | -------- |
| 0 | 8 | HISAMIDX |
| 8 | 4 | Version 2 |
| 12 | 28 | Page size, record length and both heads as in IDX-DICT-1 |
| 40 | 512 | 64 unsigned LE 64-bit root page IDs |
| 552 | 3544 | Reserved, zero |

Index i uses offset 40 + 8 * (i - 1). No physical selector slot.
Zero means no tree. Unused slots must be zero. Nonzero roots
must be distinct, in range and different from both list heads.
Reject version 1 with ENOTSUP. Recreate development fixtures.

Under exclusive access, reread the current dictionary after
allocation before changing one root. Reusing a list page can
change the head. Writing a stale copy could free a live page.
The caller supplies an owned, initialized tree or zero. No atomic
publication or recovery guarantee. Automatic growth follows in 0049e.

As in bcheck -i (A-3), check the pair read-only. Share one page
set across both lists and all trees before rejecting orphans.
For each definition require a tree exactly when live slots exist.
Full key and record correspondence remains scheduled for 0053.

### Persistent insertion (0049e)

C-ISAM 7.2, Figure 2-10 and pp. 2-18/19, keeps the lower half
in the original page and adds a root when promotion runs past
the old root. Median splits leave room for random inserts. The
sequential exception remains 0050. The manual does not specify
allocation order, page write order or a concurrent split protocol.

Read IDX-DICT-2 for each private insertion under exclusive caller
control. Use the current root and page count, even on a handle
opened before a split. Keep buffers and the saved path local to
the operation. A non-full leaf takes one descent and one leaf
write. Reject collisions and height overflow before allocation.
Reserve siblings and any new root before overwriting live nodes.
This keeps allocation failure from cutting a live tree in half,
although allocation itself can change free lists and leak pages.
Write each right sibling before its left half, then the parent.
Write a new root before changing its dictionary slot. The first
insertion uses the same publication rule for a single leaf.

This order alone cannot protect a reader following the old root.
Keep other users out throughout the operation. Future latching
must also protect shared allocator and dictionary updates across
indexes and validate saved paths if protection is dropped. No
shared scratch space, global locks, sync or rollback here. After
possible partial mutation stop using the file (HI-IDX-005).

Test first allocation, page reuse, an absorbing parent, a second
root split, duplicate runs, reopen on another descriptor, and
write errors including ENOSPC. Compare all entries and ownership.

### Persistent tree tests (0049f)

C-ISAM 7.2, Figures 2-9 and 2-10 (2-14 through 2-19), describes
routing and root growth. Test the resulting order independently
of the split positions. Apply the Highlander tie rule HI-KEY-008.
After each batch reopen both indexes, compare every leaf entry and
every keyed child maximum with a sorted array, check ownership,
and compare the five full-key seeks with array positions. Include
gaps, misses, duplicate runs, conflicting inserts and mixed order.

Repeat a cascade from the same image, injecting an error at each
read, size query and write, including short transfers. Before any
successful write require an unchanged image. Later failures must
stop immediately with the original error. Discard damaged copies.
The successful run must match the model. This tests error handling,
not rollback or crash recovery.

### Sequential leaf split (0050a)

C-ISAM 7.2 pp. 2-19 through 2-22, Figures 2-11 through 2-13,
leaves a full leaf intact when the incoming key exceeds its
maximum. Earlier leaves would otherwise stay partly empty during
ordered growth. The new leaf contains just the incoming entry.
The original maximum remains the inclusive separator.

Use the position from the existing pair search after rejecting
collisions. Index order includes descending parts and, for equal
duplicate keys, ascending record IDs. Exact subtree maxima route
a new maximum through final children only. No history or sibling
links are needed. Keep the median rule for all other positions,
including the first. The manual does not specify how to handle
ties or whether internal nodes independently select a split type.
Use the leaf decision throughout a cascade (0050b).

Check the 416/417 boundary and subsequent growth through 426.
At physical capacity compare both leaves for every position,
including descending keys and duplicate IDs inserted out of order.
Check that the original leaf is untouched on append and that the
new singleton encodes with zero slack. Retain two root splits in
the persistence test as the leaves become denser.

### Sequential propagation (0050b)

C-ISAM 7.2, pp. 2-19 through 2-22 (Figures 2-11 through 2-13),
shows the benefit of keeping earlier pages full. The figures do
not show how to split a full internal node in this case. Apply
CIS72-IDX-011 using the leaf decision for the entire insertion.
An ordinary split of the final leaf can also promote the largest
separator in its parent. That alone does not select append mode.

Keep the decision in the operation's split workspace. In a valid
tree an append passes only through final children. Reject an
append below a bounded child before reserving pages. Check the
saved child and separator before promotion. A full parent
retains every separator and its original final child. Its maximum
is still the maximum of the old leaf, so pass that same separator
up again. The new sibling has one final child and no separators.
It is a non-root node permitted by BTREE-1. A parent with room
absorbs the separator normally. If all levels split, the new root
has one separator and two children.

Test both kinds of insertion in the final leaf of the same tree.
Compare original page bytes on append, verify each new final child,
and check the promoted key and duplicate ID. Exercise an absorbing
parent, new root, invalid saved child, reopen and short transfers.

### Sequential split writes (0050c)

C-ISAM 7.2 pp. 2-19 through 2-22 specify no write schedule.
Under exclusive access, the original pages at all splitting
levels already contain the required bytes (CIS72-IDX-011).
Use the existing leaf decision to skip their writes. Keep the
validation and encoding of both halves. Write every new sibling,
the first parent with room or the new root and dictionary as
before. Median splits still write both halves.

Count bytes written to each previously live node across short
transfers. A changed node needs one page, an unchanged node none.
Check failed attempts too for writes to preserved append pages.
Reopen ordered and shuffled trees and compare both indexes and
all five seek modes with the independent model.

### Internal deletion in memory (0051a)

C-ISAM 7.2 pp. 2-22 and 2-24 describe node reuse but leave parent
repair unspecified (CIS72-IDX-012). A surviving bounded child can
only lower its maximum after deletion. Check the saved child ID and
the same strict interval as for a split, including duplicate IDs.
A final child has no local bound to change.

Removing a bounded child leaves the subtree maximum unchanged.
Removing the final child exposes its predecessor's bound as the
new maximum. Return that borrowed key and optional record ID before
clearing the slot. The caller must supply the parent-level page ID
and copy the key before reusing its source buffer. With no children
left, final_child is zero and the branch cannot be encoded.

Test every removal position in full descending and duplicate
branches. Check routing, cleared slots, encoded slack, unchanged
outputs on failure and the transition from one child to none.

### Deletion from a surviving leaf (0051b)

C-ISAM 7.2 p. 2-22 removes the index entry on deletion. For
CIS72-IDX-012, remove the exact key and physical record ID, even
on unique indexes. Report ENOENT for an absent pair. Until page
retirement is implemented, refuse to empty a leaf with ENOTSUP
before writing. This is private tree work under exclusive access.

Keep the last branch where descent followed a bounded child.
Subsequent final children share that bound. Swap input buffers
to preserve the branch bytes and compare its separator with the
old leaf maximum, including the ID for duplicates. A mismatch is
EIO. This local check does not replace full tree validation.

Rewrite the leaf alone unless its maximum changed and a bound
exists. In that case lower just the saved separator. Prepare both
images before writing the leaf, then the branch. A failed second
write can leave a stale separator. No rollback or sync yet.

Test nested bounds, intervening final children, the global maximum,
duplicate ties, descending order, short transfers and reopen. Check
the exact pages changed and detect a stale bound after write failure.

### Detaching empty subtrees (0051c)

C-ISAM 7.2 pp. 2-22 and 2-24 return empty nodes to the free list.
The manual leaves the write order open. Under exclusive access,
save page IDs by level and the last branch with two or more
children. If the leaf empties, every intervening branch loses
its only child. Remove the whole chain with one parent edit.
Keep a non-root parent with one child. Until 0051d, return ENOTSUP
before any write if the root would disappear or need contraction.

Reread the surviving parent and verify the saved edge. Removing
its final child transfers the predecessor's maximum to the nearest
higher bound, if any. Prepare both images before writing. Write
the parent, then any changed ancestor. Only then release detached
pages from the top down through IDX-FREE-1. A failed write can
leave a stale bound or orphaned pages. There is no crash guarantee.
Local checks cannot prove exclusive ownership across subtrees.

Check write order, failures, cleared bytes and duplicate ties.
Reopen a 256-level tree after retiring a chain of 255 pages and
check both neighboring keys and ownership of every page.

### Root contraction and removal (0051d)

C-ISAM 7.2 pp. 2-22 and 2-24 specify page reuse but leave root
contraction open (CIS72-IDX-012). A root without separators has
only one child. Follow that chain to the first nonempty node.
Check levels and order on the way and reject a visible link to
the removed path at the corresponding level. As in 0051c, full
ownership checking remains a separate operation.

Publish the surviving page ID once, or zero for the last leaf
entry. Do not rewrite the promoted page. Only after the dictionary
write succeeds, release the old root, the removed path below it
and any bypassed branches. A failed release may leave orphaned
pages. Write order under exclusive access does not provide crash
atomicity or rollback.

Test failed reads and publication, failed retirement, promotion
of an internal node and collapse of a 256-level tree to a leaf.
Reopen after contraction, emptying and reinsertion. Split, empty
and regrow a duplicate index beside an unchanged primary root
without increasing the file size.

### Mixed tree model (0051e)

Exercise CIS72-IDX-012 and HI-KEY-008 on two trees in one file.
Use 320 physical IDs, two possible primary values per ID and
seven duplicate groups. Fill, toggle slots with a fixed seed,
drain completely and refill in reverse slot order. Retry each
insert and removal to check EEXIST and ENOENT respectively.

Every 80 steps close and reopen. Rebuild the expected sequences
from the live slots independently of the tree and its history.
Check all leaf entries, exact separators, the five seek modes
and ownership across both trees and the free list. For the
empty state, check zero roots and unsuccessful lookups.

This is an index-only fixture. The slot limit bounds record IDs
and is zero when empty. It does not model a data file or automatic
index maintenance. Keep the routine run reproducible with seed 51.

### Deletion failures and retained links (0051f)

CIS72-IDX-012 requires a detached page before reuse. When the
final child is removed, its predecessor can become final without
a read of that subtree. In 0051e a damaged predecessor outside
the file could survive this change and deletion returned success.
Check all direct child IDs retained by the edited parent and each
branch examined during root contraction. Reject out-of-range IDs,
the node itself, the old root and the retiring child at that level
with EIO before writing. This local check does not prove global
ownership or validate the contents of unvisited siblings.

Replay short transfers with a failure at each callback. Require
the original error and no further I/O. A failure before the first
completed transfer to disk leaves the fixture unchanged. Later
failures can leave partial pages, stale separators or orphaned
pages. Discard the failed image before the next test (HI-IDX-005).

### Public handles (0051k8a2, HI-API-001)

C-ISAM isopen returns a descriptor and isclose releases it
(8-44 and 8-20). Use owned pointers for a similar lifetime, with
an explicit environment for ownership and per-thread diagnostics.
This supersedes earlier public new/open and close/free sequences.
Rebuild callers. No disk bytes change.

The environment tracks shared pairs. Each worker owns its file
handles and cursors. Keep separate allocation and binding private
for injected backends, handle reuse and inspection after failures.
The public open calls clean up on failure. Preserve errno across
cleanup. Read environment diagnostics before destroying the owner.
A failed public environment open or close cannot supply a borrowed
diagnostic. A file rejected for outstanding cursors remains usable.

### Fixed-length buffers (0051k8a3, HI-API-002)

C-ISAM already knows the size from isbuild, which likely explains
why fixed transfers take only a record pointer for the payload.
Use the validated length cached on the open file for direct and
cursor access. The same signatures apply to the transaction stubs.
A void pointer carries no object size. Supplying a shorter buffer
is a caller error and cannot be diagnosed here. Applications can
inspect the schema after open. Disk validation is unchanged.

For variable records C-ISAM uses global isreclen (8-47, 8-68).
Plan separate calls with explicit lengths so independent workers
do not share mutable length state.

### Build and open (0051k8a5, HI-API-003)

Follow isbuild and retain both new descriptors. This avoids a second
path lookup and lets the caller use the file immediately. Keep our
exclusive creation rule. The cited manual pages do not establish
the exact behavior for an existing name. Build and open share the
registry, locks and metadata reader. Reading the new metadata costs
one validation pass and gives the handle its own schema without a
second copying algorithm. On failure attempt to close and remove
only newly created components. Preserve the first error. A later
explicit close failure never removes the file. As before, serialize
creation against other access to the same paths. No atomic creation
of the pair across crashes is implied.

## Declarative table build (0051m1)

C-ISAM 7.2 describes a key with k_nparts and a bounded array of
parts. isbuild takes a primary descriptor and isaddindex adds
secondary keys (8-16 to 8-18 and 2-9). Separate calls allow indexes
to be added after creation. Here a caller can describe all initial
indexes together so build can validate them before creating a pair.

Use the existing limits on indexes and parts. Zero-initialized slots
avoid hand-maintained counts. Index positions preserve persistent IDs
even across gaps. Parts form a dense prefix because their order
defines comparison. Expand one table at a time into a temporary
schema and use the ordinary build path. Callers can keep a static
array of tables or build schemas incrementally to save space.
Locks and failure state stay with the open pair in each environment.

## Unique indexed insert (0052a)

C-ISAM 7.2 iswrite (8-68) maintains each index and returns the
physical record number. Map EDUPL to EEXIST. Keep application ID
allocation separate. Unlike isrewcurr and isrewrec (1-26), future
updates must preserve the primary key. Beep uses it as a stable
reference. A primary is optional, unique and possibly composite.
The application owns references and decides whether zero is valid.

Hold the pair write lock from the first uniqueness probe through
the last tree insertion. Probe every key before consuming a slot.
Extract keys again for insertion to bound scratch space to one key.
Use fresh dictionary state for each tree mutation after possible
growth. Publish the slot only after all indexes succeed. Apply
0051m on failure after a write attempt. No rollback yet.

For each unique tree, bcheck compares leaf keys with the selected
bytes of live records and counts entries. Strict key order excludes
two entries for the same record once their bytes match. Equality
with the live count then proves coverage without another bitset.

## Exact unique lookup (0052b)

C-ISAM 7.2 isread with ISEQUAL (8-46 to 8-48) takes key fields
in the record buffer and fills the record on success. It sets
isrecnum and establishes a current record. Reusing the layout likely
spared callers from packing composite keys. Keep that convention and
require every byte of each selected field, including fixed padding.

Use the existing explicit index ID and slot output instead of shared
position and global state. An independent cursor keeps its position.
Hold the existing pair read lock through lookup, fetch and comparison.
A hit must point to a live slot with the requested key. A miss alone
cannot establish that the tree covers all records. Use bcheck for that.

## Indexed cursors (0052c, proposal for review)

The public implementation is still physical-only. See CIS72-CUR-003
through 005 and the 0052c acceptance cases in REQUIREMENTS.md.

### Position and read

C-ISAM 7.2 isstart (1-30, 8-61 to 8-62) selects an index and a
starting position without fetching the payload. After a successful
start, either ISCURR or the first ISNEXT can fetch the selected row
(isread, 8-47). The example on 7-16 reads ISCURR, then ISNEXT.
One plausible reason is that a sequential read loop could start
at an arbitrary key without a separate first read.

Keep the existing Highlander convention for both cursor types.
Open selects one index for the life of the cursor. first, last and
find position immediately. get reads that position without moving.
next and prev always move, even before the first get. This gives up
the initial ISNEXT shortcut to avoid a hidden first-read flag.

Use the current find signature. Its pointer denotes a record with
the search fields at their schema offsets, as with isam_record_find.
Use zero or the full extracted width for a complete key. For a
padded 32-byte field, zero selects all 32 bytes. A length of three
would request a prefix. Defer prefixes to a separate change.
Return ENOTSUP for shorter positive lengths and EINVAL above the
full width. Keep partial numeric fields out of the first version.

Use index comparison order, including descending key parts, for
EQ, GE, GT, LE and LT. Cursor direction affects first, last, next
and prev only. For an ascending cursor, next seeks GT and prev LT.
Reverse these for a descending cursor. Use actual tree extremes for
first and last. No invented minimum or maximum keys are needed.

### Position across calls

Start with unique keys. Save the complete matched key and physical
slot. The 0047 lookup currently returns only a slot. Copy the key
from the selected leaf before its page buffer goes away. A GE search
for 12 that lands on 20 must advance past 20, not past 12.

Take the existing pair read lock once per operation. Reuse locked
helpers to avoid recursive locking. Read current tree metadata when
seeking. Release the lock before returning to application code.
A paused cursor retains no page, path or latch. A writer can split
the tree between calls. A fresh descent costs more than following
a cached path. Measure it before adding any cache.

Under the same lock, get must verify that the saved position still
identifies the requested key and live row. In the insert-only stage
a mismatched hit is EIO. Before indexed delete or update ships,
distinguish movement from damage by checking the current mapping.
If the saved pair disappeared, return ENOENT and retain the key for
the next strict seek. A current mapping to a missing or mismatched
row is EIO. Recreating the same key in the same slot is indistinguishable
from the original. This is a position, not a snapshot or a row version.

A combined move and read could save a call and close the interval
between positioning and fetching. Defer it until we review a real
scan loop. No transaction locks, on-disk changes or recovery changes.

## Physical cursor reads (0052c2)

Supersede the physical movement API of 0033 and the separate get
proposal in 0052c. C-ISAM 7.2 (1-28, 8-46 to 8-48) lets a caller
reverse direction on each read. isstart (8-61 to 8-62) selects a
starting position without returning a payload. The first CURR or
NEXT can fetch it. Extend this to PREV for symmetric reverse loops.
Opening alone has no start position. Use read FIRST or LAST to
fetch immediately. Neither exhaustion nor restart requires close.

Use one pair latch for selection and payload. A physical position
consists of a slot and a pending bit. If a pending slot was deleted,
NEXT or PREV continues in the requested direction. CURR still
reports a missing slot. Reuse exposes its new occupant as before.
Publish only after a complete read. Keep explicit worker cursors
and an optional slot output instead of a global isrecnum. Indexed
start and read modes remain separate work.

## Flag families (0052c2a)

C-ISAM 7.2 passes integer modes and key descriptors (2-7 to 2-8,
8-44, 8-46). Keep the compact expressions for combining a key type,
direction and byte order. Use distinct C enums for transaction modes,
cursor modes, seek bounds, index policies and key flags. Equal
numeric values in different families need not imply equal meaning.
Index identifiers and counts remain numbers. Validate fixed-width
disk fields before assigning them to enums. Never persist an enum
object or depend on its size.

Use GCC and Clang enum-conversion diagnostics for direct mixups.
C permits integer conversions and bitwise expressions can lose their
enum type. Retain argument assertions and disk validation. Recompile
callers after the header change. The former flag macros are now C
constants and cannot be tested with preprocessor conditionals.

### Castle Bravo (0052c3)

Test HI-API-006 with one writer so every read has at most two legal
answers. Four workers own separate handles and cursors. Between two
barriers each issues one call. Only the coordinator touches the model.
It computes eligible slot intervals from each previous position and
checks the result against both versions of the table. Every eleventh
round uses start without a writer because start returns no slot ID.
A successful read supplies the next anchor. A failed CURR keeps it.

Each 264-byte record encodes its physical slot and generation in
every word. Periodically target the first reader's predicted hit for
an update. Other writes drain, refill and update the table in cycles.
The 4400-round smoke test allows 4000 writes, at most 800 targeted,
leaving at least 3200 for the 3063 operations in one complete cycle.
After join, run the paired checker used by bcheck, reopen and compare
both full scans with the model. Refresh a 120-second watchdog every
1024 rounds. A mismatch retains the fixture for inspection.

This checks individual calls, not global ordering across readers.
The barriers permit contention without guaranteeing a schedule.
Keep the forced interleavings in isam_mt_test.c and the deterministic
cursor failure tests in isam_test.c.

### Castle Bravo indexes (0052c4)

Two writers insert adjacent IDs in either order. For N users, ID i
has secondary key N+1-i. Two readers probe the new rows through
both indexes, one primary first and the other secondary first.
A miss then a hit is legal. A hit then a miss is impossible because
there are no deletes. After the barrier both indexes must return
the slot published by insert. Check earlier rows during growth too.

All mutations and lookups use the public API. The pair write lock
serializes structural changes. Wide keys force low fanout. After
join, check the pair offline, reopen, inspect both root levels and
repeat every lookup. Do not emulate indexed UPDATE or traversal.

### Indexed cursor position (0052d)

Use the HI-API-006 pending rule in both orders. The manual explicitly
covers first CURR and NEXT after start. Returning the same row on
first PREV is our symmetry rule. A direct keyed read consumes the
hit immediately. Keep LT and LE private to the tree. Public cursor
modes EQ, GT and GE use complete fields from the supplied record.

Remember the matched key and slot. Descend from the current root
under one pair read lock per call. FIRST and LAST follow extreme
children without inventing a sentinel for arbitrary collations.
Start copies the hit without fetching data. Read validates the live
slot and its extracted key before publishing a position. No page or
lock survives the call. Inserts may split the root between calls.
At 0052d indexed update and deletion were disabled. See 0052f
for missing anchors after deletion.

### Castle Bravo traversal (0052d1)

Extend 0052c4 with six cursor owners. Four sweep both indexes in
both directions. One does keyed primary reads, alternating random
queries and keys being inserted. One reverses every seven rounds.
Two of the scan workers also retain the 0052c4 exact find checks.
A seeded permutation assigns each ID to an insert round. Seed zero
keeps the original ascending input. Scheduling remains independent.

Bracket two inserts and six cursor calls with barriers. After the
second barrier, check each cursor against all earlier rounds plus
the returned insert, if any. Ignore the other in-flight insert.
This minimal visible set must yield the observed nearest hit or
EOF. A closer earlier row cannot be skipped. A miss never requires
either concurrent insert to be visible. The model checks individual
calls, not the existence of a single schedule across all six readers.
Only consult a slot after its writer has reached the second barrier.

After the paired check and reopen, walk every row in each direction
on each index. Compare the entire payload and physical slot against
the arithmetic mapping and insert results. Exercise restart after
EOF on the same cursor. No private tree traversal supplies the oracle.

### Prefix positioning (0052e)

A partial length selects a starting point, not a range constraint.
Compare the leading parts in index order. Count packed key bytes,
excluding gaps in the record. Restrict a final byte part to the
remaining significant bytes. Splitting an integer could violate the
tree order, for example when the first byte is the least significant.
Keep the existing guard there.

Use a call-local shortened definition for query extraction and bound
comparisons only. Full keys sharing a prefix form a contiguous run,
so existing lower and upper bounds work for branch maxima and leaves.
Padding with invented suffix values would depend on part type and
direction. Keep the full definition for decoding, order checks and
copying the selected key. No changes to the schema or disk layout.

Scan baseline (0052d1 and 0052e): in a temporary GCC release build
of isam_bravo_index_test, wrap pread, fstat and pthread_rwlock_rdlock.
Reset thread-local counters at entry to walk and read them just after
its EOF check. With 4096 rows and seed zero, each of the four walks
used 4097 read locks and 8193 fstat calls. Primary forward and reverse
used 24580 and 24850 pread calls, secondary 28677 and 29247. Both
builds gave these counts. Tree shape can vary with writer scheduling.
These are call counts for full scans, not timings of prefix searches.

### Indexed deletion (0052f)

Follow isdelete (C-ISAM 7.2, 8-26) under one pair write lock.
The key identifies the target when the call runs. Using a previously
observed slot could delete its new occupant. Keep isdelrec-style
deletion restricted to unindexed tables. Do not require a surrogate
ID: a composite primary works as well. Use the stored row, never
caller-supplied secondary fields, to verify and remove entries.
Keep the original bytes through removal, then mark and push as in
0029a. As with insert, WAL and rollback remain future work. A failed
write stops ordinary access on the active pair, not across reopen.

Manual pages 1-37, 4-11, 8-25 to 8-26 and C-3 describe space reuse,
locking and absent current records. They do not promise detection
of identical key and slot reuse on unlocked reads. Our cursors retain
no lock across calls. Preserve the selected key as a movement anchor
when the current pair disappears. A pending NEXT or PREV skips a
missing or replaced pair. The new occupant can still be observed if
both key and slot match. Use permanent application keys for identity.

### Indexed update (0052g)

C-ISAM 7.2 isrewrite (8-56) selects by the unique primary in the
replacement. It maintains secondary keys and leaves the current
position alone. isrewrec (8-55) selects by record number and allows
primary changes. Presumably the separate selector makes that possible.
The manual does not specify the order of page writes.

Follow isrewrite with isam_record_update_key. A different primary
selects a different row. For isam_record_update on indexed files,
require a primary and compare its bytes with the stored primary
before writing (HI-IDX-004). This keeps Beep references stable and
rejects stale slots with a different owner. Neither call detects
reuse of the same primary or concurrent edits to non-key fields.

Hold the pair write lock through validation and publication. Verify
old entries and check every changed key for conflicts before writing.
Move only changed secondary entries, then replace the payload. Keep
cursor anchors as in 0052f. No disk layout change. The lock excludes
other workers during the call. It cannot undo partial writes (0051m).

### Castle Bravo indexed CRUD (0052h)

Exercise the 0052f and 0052g contracts with eight worker handles.
The C-ISAM operations are described on pages 8-26 and 8-55 to 8-56.
A scan spans calls without a snapshot. A secondary key can cross
the cursor, so a scan can miss a row or see it twice. Require strict
key order and complete, valid rows. Primary keys of retained rows
cannot move, so a primary scan must visit each retained row once.
Use barriers for exact checks before slot reuse. Writer ownership
follows the input permutation. During refill readers must not read
slot assignments that another worker is replacing. No new locks in
the library and no assumption about the order of competing inserts.

### Application ID blocks (0051k9)

C-ISAM 7.2 isuniqueid (8-64) advances a per-file sequence. As with
issetunique (8-60), recovery must preserve advances across rollback.
These calls specify no block size. Reserve 16 at a time to amortize
the measured sync cost. No public API or disk format change.

Supersede the per-call header read in 0042r2. All handles share one
range under the existing pair write lock. Track last_issued (including
values skipped by a floor) and last_reserved. Equal bounds mean empty,
including a new zeroed pair. On refill read and validate the header.
Reject a counter below this pair's previous reservation. Clamp the
last block to UINT64_MAX. Write both copies and sync before publishing
any value. A cached allocation performs no storage I/O. A floor inside
the block skips numbers in memory. Beyond it, persist first minus one
and discard the block, leaving the next allocation to refill.

Closing the last handle discards unused numbers, just like process
exit. Never rewind on close. Other handles retain the range while
the pair survives. The two copies detect some incomplete writes.
They cannot establish that a matching header is current. Future WAL
must redo reservation advances and must never undo them.
