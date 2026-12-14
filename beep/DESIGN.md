# Beep design

Last reviewed: 2026-12-14

This document records architectural decisions and implementation
contracts. It is not a claim that every planned feature is implemented.
See [TODO.md](TODO.md) for progress and remaining work, and
[schema.md](schema.md) for detailed storage invariants.

Read [AGENTS.md](../AGENTS.md) before working on this project. The
current source and public headers are authoritative for existing APIs.
Resolve any discrepancy with the maintainer instead of silently
changing an established contract.

## 1. Purpose and scope

Beep is a discussion platform combining Reddit-style communities,
posts, comments and votes with Slashdot-inspired moderation and
metamoderation. Popularity and moderation quality are separate things.

Build the database service first. It must be independently usable,
testable and maintainable before developing the application service.
A browser, GUI or Qt application is not required to develop or test the
storage API. Small standalone command-line tools are permanent
administration and diagnostic tools, not disposable test code.

Beep lives in the Highlander monorepo. Prefer simple C and the existing
Meta library over additional dependencies or generic frameworks.
Do not introduce Git submodules or subtrees for internal components.
The current licensing terms are in ../COPYING and LICENSE. Do not
assume that proprietary terms revoke rights under earlier releases or
supersede third-party licenses.

## 2. Architecture

Target architecture (beepd and its client-facing API are future work):

    Web clients
         |
    highlanderd (HTTP / presentation)
         |
    libbeep_client.a / beepd (application policy)
         |
    libbeepdb_client.a / beepdbd (storage operations)
         |
    Berkeley DB + local media files (media implementation pending)

The existing Beep directories are:

- common/: record ADTs, data types, request constants and cbuf.
- beepdb_client/: public database client API and wire exchanges.
- beepdbd/: BDB environment, database operations and request handlers.
- beep_client/ and beepd/: reserved for the application-facing layer.
- tools/: standalone CLI clients using libbeepdb_client.a.
- tests/: test programs and shell-driven integration tests.

Keep database implementation details out of the public client API.
Only beepdbd and deliberate offline storage-maintenance tools should
access BDB directly. Ordinary clients must use the daemon.

Berkeley DB is the selected implementation. PostgreSQL is the only
alternative currently contemplated; do not propose a new database
engine without a concrete reason. Do not introduce an ORM or an
unnecessary database abstraction layer.

### Responsibility boundaries

beepdbd owns persistence, identity allocation, indexes, integrity,
transaction boundaries and derived counters. It provides explicit
atomic operations rather than a general-purpose remote record editor.
It does not decide application authorization, ranking, moderation
policy or what the current time is. The caller supplies timestamps.

beepd will own authentication, authorization, workflow and application
policy. Where a policy check must be atomic with a mutation, express
its required preconditions as a storage operation instead of relying
on an earlier independent read. Do not assume a valid foreign key
implies permission to perform an operation.

### Connections and concurrency

beepd is the single logical database client in production. Its pool
contains multiple persistent connections to beepdbd. Each connection
has at most one outstanding synchronous request. Borrow, use and
return a connection; replace it when an exchange fails. There is no
planned request multiplexing or asynchronous protocol dispatcher.

The intended capacity hierarchy is:

    web-to-beepd connections < beepd-to-beepdbd connections
                            <= beepdbd worker capacity

This assumes a request needs at most one DB connection at a time.
Admission pressure should normally reach the web tier first; extra
connections cannot eliminate database lock or I/O waits. Background
workers must not exhaust the foreground connection budget.

Current beepdbd uses 40 worker threads, a queue of 10 and TCP. These
are implementation settings, not final production sizing. The test
CLI connects to localhost, default port 3000. The current server
explicitly uses SOCKTYPE_TCP; TLS is not established by the presence
of command-line flags. Production transport, listener isolation and
access controls remain to be designed and verified.

### Process lifecycle

Follow Meta's process coordinator contract. Each service object owns
its resources. A failed do operation cleans up its own partial work;
the coordinator undoes only earlier successful do operations. Run
starts after all do operations succeed. Shutdown releases a running
service, and free releases the object itself. Do not add a generic
restart/idempotent-cleanup framework without a demonstrated need.

Beepdbd admits requests after header validation, before invoking a
handler. A single mutex protects admission and pending_requests.
Admission opens only after successful database startup. Shutdown and
startup undo close admission, wait for every admitted handler to return,
then stop the checkpoint thread and close sequences, databases and
BDB. A rejected request closes the connection without a reply.
Admitted requests finish normally, including transaction completion and
response transmission. No handler holds the admission mutex while
performing database or network I/O.

The BDB object and its request gate outlive all TCP callbacks, even
after storage teardown. Free the TCP server before freeing the BDB
object. Idle connections and incomplete requests can still delay TCP
shutdown; socket wakeup, bounded I/O and queue shutdown are separate
Meta lifecycle tasks. This gate protects the database, not every aspect
of the daemon's shutdown latency.

## 3. Record and wire conventions

Use named opaque ADTs with public headers (e.g. beep_user.h), private
record definitions (beep_user_internal.h) and implementation files
(beep_user.c). Preserve the public setters/getters for constructing
and reading records, import/export and standalone clients. A setter
on a local ADT is not permission to overwrite a stored record.

Keep native records simple and fixed-width where practical. Place
primary and foreign keys first, then numeric fields (widest first
where practical), then strings (shortest first), keeping related
fields together. Preserve record layouts once persisted data matters.
Current name/nick, email and text capacities are 50, 500 and 1023
bytes respectively, plus a terminating NUL. Longer bodies and any
layout changes require explicit decisions and migration planning.

Use dbid_t (signed 64-bit) for identifiers and timestamp (signed
64-bit) for time values. Sequence-generated IDs are positive and
immutable; zero means unassigned or an explicitly optional reference.
Sequences may have gaps. Do not infer the next ID or require a
contiguous sequence. Composite relations use struct relation_key:
object_id first, then user_id. Other composite keys have named types.

Current BDB keys and records use native representations. Their
physical layout is not a portable interchange format. Never transmit
raw C structs or padding over the wire. cbuf is the typed record and
request protocol. Each record write/recv handles its object payload;
the caller handles request/reply framing and flushing.

The current BEEP_VERSION is 0x04. Request IDs are unique uint16_t
values defined in common/beep_constants.h. Preserve existing IDs;
add new ones in unused ranges. Incompatible wire changes require an
explicit version/migration decision. The server uses a static indexed
handler table in dispatch.c and per-entity handlers, not a growing
switch in main.c.

Public Beep headers have C++ linkage guards for future Qt tools.
This does not certify full C++ compatibility of the Meta headers.

## 4. API and error contract

Use status_t, success, failure and fail(errno_value) from Meta. Do not
return raw integer 0/1 in place of the named status values.

- On success, preserve the caller's errno in the public client API.
- On failure, return failure and set an appropriate errno.
- Add assigns a generated ID to the caller's ADT only after a
  successful server commit and a valid reply.
- Get leaves the destination unchanged on failure. List leaves its
  destination records and output count unchanged on failure.
- The caller owns the connection. Conservatively discard it on
  failure, as specified by the current public client contract.
- A lost or invalid reply is not proof of rollback. Do not blindly
  retry a mutation after an uncertain transport or commit outcome.

Use stable protocol status codes independent of the OS and BDB:

    BEEP_STATUS_OK        success
    BEEP_STATUS_INVALID   EINVAL
    BEEP_STATUS_EXISTS    EEXIST
    BEEP_STATUS_RETRY     EAGAIN
    BEEP_STATUS_IO        EIO
    BEEP_STATUS_NOTFOUND  ENOENT
    BEEP_STATUS_BUSY      EBUSY

Protocol mismatches may map to EPROTO on the client. A malformed
request or an unsuccessful exchange may require closing the connection.
Preserve errno around cleanup where necessary. Translate BDB errors
at the storage boundary; do not expose raw BDB status values on the
wire. Check BDB 5.3 behavior for unique secondary keys explicitly.

Assert all applicable argument preconditions at entry to public,
static and wrapper functions. Assertions detect programming errors.
Validate external data at the input boundary and use runtime errors
for operational failures, malformed inputs and violated storage
constraints. No side effects in assertions. Tests must remain active
with NDEBUG. Do not null out freed handles merely to conceal misuse.

## 5. Atomic operations and integrity

Never read an entire record in one request, modify a field in the
client, then overwrite the record in another request. That loses
concurrent changes. Use field-specific server-side operations.
For flag words use atomic set/clear masks with disjoint bits. Treat
moderator permissions the same way. Update coupled fields together,
e.g. moderation points and expiry, or edited text and modified time.

A mutating storage operation owns one explicit transaction. Read the
records to be changed with DB_RMW, calculate the change from current
values, check all required references and apply all related writes.
Commit once. Abort on any preceding failure. Never abort a transaction
handle after it has been consumed by commit. Check commit and rollback
results. Keep network I/O outside database transactions.

For shared helpers, pass the owning transaction explicitly; never
start or commit a nested independent transaction just to change a
counter. Use a consistent locking order and verify contention tests.
Do not claim deadlock freedom or crash durability from a clean test run.

The environment enables automatic deadlock detection with
DB_LOCK_DEFAULT. On a rejected lock request, abort the owning
transaction before reporting EAGAIN. Retry only a known aborted
operation; a lost reply or failed commit is not evidence of rollback.
Lock timeout policy remains a separate qualification task.

Native BDB secondary indexes enforce unique keys and enable reverse
lookups. DB_DUPSORT is used for non-unique indexes. Foreign associations
provide RESTRICT (DB_FOREIGN_ABORT) or CASCADE (DB_FOREIGN_CASCADE).
Cascade only independent leaf records without cross-record accounting.
Votes, content, moderation, tags and media references require explicit
operations when deleting them affects counters or related history.
See schema.md and bdb_server.c for the actual association definitions.

All derived counters must be consistent with their contributing
records. Current Post/Comment add/delete operations update User.posts
or User.comments within the same transaction. New posts/comments must
start with zero vote/moderation counters. Subsequent vote or moderation
operations will update affected content and user counters atomically.
No public unrestricted counter-update API should be added.

Important current exception: user_add accepts caller-supplied User
statistics; existing round-trip tests use that behavior. Before final
qualification, decide how ordinary account creation and a trusted
import path should differ. Do not silently break the existing tests or
pretend arbitrary imported counters prove integrity.

### Pagination

Use the existing B-tree indexes rather than scanning entire tables.
List operations return a bounded page, currently 1..64 records. Each
page is its own transaction, closed before the reply is sent. An empty
page succeeds; an unknown positive filter key normally gives an empty
page. A list is not a cross-page snapshot under concurrent mutations.

Pass after == 0 for the first page; then pass the last returned ID.
The continuation is exclusive. It must work even when that key was
deleted between requests. Native byte order means B-tree order is not
necessarily numerical ID order. Do not implement the continuation by
adding one to an ID. For composite keys use the fixed filter component
and the last counterpart ID. Use the existing range/duplicate cursor
patterns. Return full ADTs for ordinary records and small named entry
structs (both IDs plus record data) for relation lists.

## 6. Account, content and moderation policy

### Users and invitations

User has unique name, nick and email indexes, a recommendation
reference, restrictions, flags, raw activity/vote/moderation counters
and a moderation point allowance with expiry. Keep raw counters in
User rather than storing an arbitrary derived karma formula. Physical
record splitting may be considered later without changing the public
logical ADT.

recommended_by_user is immutable in ordinary operations. Zero denotes
an administrative/root account. Nonzero references must already exist
at insertion; this keeps the recommendation graph acyclic without
using timestamps as evidence of ancestry. The reverse index permits
walking the invitation graph. Restrict a User's recommendation ability
independently. Recommendation graphs are useful for investigation and
trust analysis, not automatic proof of wrongdoing by descendants.

Global restrictions are separate timestamp fields for login, posting,
moderation, metamoderation, recommendation and ghosting. The intended
application convention is zero for no restriction, a future time for
a temporary restriction and INT64_MAX for indefinite restriction.
beepdbd stores times as supplied. Local blocking is a separate Sub
relation. Preserve a content-level ghost flag where needed so expiry
of a global restriction does not publish old spam automatically.
Specific flag bits and authorization policy belong to beepd.

### Sub, rules and local relationships

Sub creator and created are immutable in the ordinary API. Name is
unique and nonempty. Title and description may be empty. Subscribers
and Moderators are unique (sub_id, user_id) relations. Moderator roles
have an opaque permission bitmask; the application defines its bits.
Rule position is a caller-managed uint32_t. Duplicates, gaps and empty
text are allowed by storage; sort rules for presentation in beepd.

BlockedUser has a composite key and an immutable issuer and creation
time. Expiry and reason can be changed individually. The issuer must
be an existing User but need not have an existing Moderator relation
at the storage level. Removing a moderator role does not revoke a
block; expired records remain queryable. Deleting the issuer is
restricted while references remain. Sub or blocked-user deletion
cascades to applicable block records.

### Posts and comments

Post author, Sub and creation time are immutable in ordinary CRUD.
Text/title/URL changes carry a caller-supplied modified timestamp;
flags-only edits do not implicitly modify it. Empty fields are allowed
at the storage level. Comments have immutable post, parent and author.
A parent ID of zero denotes a root; otherwise the parent must already
exist on the same post. This prevents cycles in ordinary creation.
Listing by Post includes roots and replies; listing by a positive
parent returns direct replies only. A parent with replies cannot be
physically deleted through ordinary CRUD.

### Votes and moderation

Keep user votes separate from Slashdot-style moderation. PostVote and
CommentVote are separate tables, each keyed by (target_id, voter_id).
The existing Vote layout is unchanged. Only (1,0) and (0,1) are valid
stored contributions. No vote is represented by absence of the row.
Set inserts or replaces atomically. Created is supplied by the caller
on insertion and retained on replacement; an identical set succeeds
without changing the record. Delete physically removes a vote and
returns ENOENT if absent. Self-votes are permitted in storage; voting
eligibility and any automatic votes are application policy.

Target up/down counters and the corresponding User counters of its
author represent current received votes, not lifetime statistics.
Apply the difference between old and new contributions to all three
records in one transaction. Reject inconsistent counter arithmetic;
never touch unrelated activity or moderation counters. Target/voter
foreign keys remain restrictive. Ordinary creation of content does not
create a vote. See TODO.md for implementation and verification status.

Moderation points are an expiring allowance. Moderation changes and
point spending must occur atomically. Metamoderation evaluates the
fairness of a moderation action; it is not simply another popularity
vote. Keep moderation and metamoderation records and their statistics
separate. Rules for refunds, eligibility, scoring, reason codes and
trust calculations remain application design work.

### Deletion and anonymization

Ordinary delete means physical delete subject to foreign constraints.
Deactivation and account restrictions are separate operations. The
existing User.deleted field/update remains present; do not introduce
an implicit soft-delete filter across every database operation.

Deleting an account does not implicitly erase its contributions.
Design explicit contribution removal and anonymization operations.
A user leaving a community, a spam account, and a long-standing user
with abusive behavior may require different application workflows.
Preserve discussion structure where lawful and appropriate. A dedicated
anonymous account, if used, must be chosen by beepd, not hardcoded to
ID 1. Reassignment must update all relevant counters and references.
Consider content, metadata, logs, backups and legal retention when
claiming anonymization; removing a username alone is insufficient.

## 7. Local media (planned)

Store uploaded media locally; do not hotlink embedded media. External
links remain permissible. MediaBlob describes deduplicated local bytes
identified by a unique lowercase SHA-256 hexadecimal string (64 chars
plus NUL). Media represents an individual upload and owner. Keep file
bytes outside BDB. PostMedia and CommentMedia represent attachments
with their own composite keys, order and caption.

Reference counters must be updated with attachment/upload mutations.
Do not treat a filename or remote URL as a filesystem path. Stage and
verify file writes, publish atomically within the local filesystem,
and reconcile interrupted file/DB operations. Deduplication must not
bypass ownership or publication policy.

Media publication is independent of upload: pending, approved,
quarantined or rejected. No public media access before approval.
Background scan workers and human reviewers record distinct results,
including model/version and time. Automated analysis is not the final
publication decision. Coordinate work claims, retries and collection.
Garbage collection must respect reference counts, quarantine and
lawful evidence/retention obligations. See schema.md for details.

## 8. Build, tests and maintenance

The unified Makefile builds debug, release and sanitizer variants
under .build/<toolchain>/<build>. Use the repository's own headers
and archives, not installed copies of the same libraries. Preserve
GNU C17 and strict warning flags, including -Werror. Follow AGENTS.md.
The Beep application is not currently an installed public product.

    make -sj8
    make -s check-beep

The top-level check-beep runs the debug variant. To exercise other
variants, use BUILD=release or BUILD=san explicitly and verify the
actual test invocation and output. Ordinary make builds the programs;
tests run only when requested. Existing tests use POSIX shell and C,
not an external test framework.

For each new operation: agree on the contract, create CLI and tests,
implement, review, run the real integration suite and record the
result. Test both successful and rejected operations, indexes,
rollback and concurrent changes where applicable. Use disposable
BDB environments and bounded test runtimes. CLI tools use only the
public database API, print data to stdout, diagnostics to stderr and
meaningful exit status codes. See tools/README.md for exact syntax.
The separate foreign_keys.c test intentionally exercises BDB directly.

Long-term maintenance requires an independent beepdb_check, portable
logical import/export, recovery tests and performance measurement.
Keep those as explicit deliverables before beginning beepd. See
TODO.md for the qualification gates and remaining modules.

Do not commit, push or modify the maintainer's working tree without
explicit instruction. Provide git-apply-compatible patches. Verify
against current upstream, report exactly what was tested, and do not
confuse stub compilation or patch application with full integration.
