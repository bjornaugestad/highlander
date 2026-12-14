# Beep development TODO

Last updated: 2026-12-14
Repository: bjornaugestad/highlander, master
Reviewed Git tree: 727faddba82204392192d15ab3db29e30be49583

Read [AGENTS.md](../AGENTS.md), [DESIGN.md](DESIGN.md) and
[schema.md](schema.md) before continuing. Inspect the current source
and the actual Git revision at the start of each session. The tree
above records the source snapshot used when writing this document;
it is not a commit ID or a claim that later changes were reviewed.

The current task is **21 - Tags and PostTag**. Continue building and
qualifying beepdbd before implementing beepd. No GUI is required.

## 1. Completed work

Checked items are implemented in the reviewed source. Test status is
based on the maintainer's reported Fedora verification through 20e,
not an independent rerun on this date. This is functional test
coverage, not a certification of all code paths or concurrency.

- [x] Unified monorepo build, separate debug/release/san outputs.
- [x] Common record ADTs, typed cbuf serialization and dispatch table.
- [x] BDB schema, sequences, secondary indexes and foreign keys.
- [x] Recommendation ancestry, restrictions and User statistics.
- [x] User add/get/update/delete, unique secondary lookup and lists.
- [x] User CLI, parallel operations and graceful restart tests.
- [x] Beep C++ linkage guards; proprietary licensing files updated.
- [x] 12 - Sub CRUD.
- [x] 13 - Sub lists, including creator index lookup.
- [x] 14 - Subscribers: composite-key CRUD and two-way lists.
- [x] 15 - Moderators: permissions and two-way lists.
- [x] 16 - Rules: CRUD, position and per-Sub lists.
- [x] 17 - Blocked users: issuer, expiry, reason, two-way lists.
- [x] 18 - Posts: CRUD, two-way lists and User.posts accounting.
- [x] 19 - Comments: CRUD, tree relations, three list directions and
  User.comments accounting. Tests include rejected Post/Comment
  deletes and rollback of associated counters.
- [x] 20 - Votes: PostVote and CommentVote, transactional counters,
  concurrent mutations, graceful restart, deadlock detection and
  request draining before BDB shutdown (20a through 20e).

The tables and ADTs for most remaining entities already exist. Their
presence in common/ or in bdb_server.c does not mean that their storage
API, CLI, application policy or tests are implemented.

Current test entry point:

    make -sj8 && make -s check-beep

check-beep uses a separate environment for the native foreign-key test,
then a fresh daemon environment for user_add.c and the shell suites:

    user_cli.sh
    user_list.sh
    user_parallel.sh
    sub_cli.sh
    sub_list.sh
    subscriber_cli.sh
    moderator_cli.sh
    rule_cli.sh
    blocked_user_cli.sh
    post_cli.sh
    comment_cli.sh
    post_vote_cli.sh
    comment_vote_cli.sh
    vote_parallel.sh
    user_persistence.sh
    vote_persistence.sh --restart user_persistence.sh
    vote_persistence.sh

The restart marker is a run-tests.sh argument, not an argument to the
persistence test. No crash-recovery or power-loss claim follows from
this controlled restart. Ordinary check-beep selects the debug build.

## 2. Completed task: 20 - Votes

### Existing code and storage

Read common/beep_vote.h, common/beep_vote_internal.h, the implementation
beep_vote.c, common/beep_relation_key.h, beepdbd/bdb_server.c and the
Post, Comment and User record layouts and CRUD implementations.

The existing record is:

    struct vote_tag {
        timestamp created;
        int32_t upvotes, downvotes;
    };

Post and Comment votes are separate databases with a common Vote ADT.
Both use (target_id, voter_id) as a composite primary key. Secondary
indexes already exist in both directions. The relevant database IDs:

    DB_POST_VOTE
    DB_POST_VOTE_USER
    DB_POST_VOTE_POST
    DB_COMMENT_VOTE
    DB_COMMENT_VOTE_USER
    DB_COMMENT_VOTE_COMMENT

Both target and voter references are restrictive; vote deletion must
not bypass accounting. Targets carry separate uint64_t upvotes and
downvotes; User carries post_upvotes, post_downvotes, comment_upvotes
and comment_downvotes.

### Decisions agreed with the maintainer

- [x] Binary votes (1,0) or (0,1); retain the existing record layout.
- [x] Atomic set (insert or replace); identical set succeeds unchanged.
  Neutral means no record; deleting a missing vote returns ENOENT.
- [x] Current received vote counts belong to the target author.
- [x] Created is immutable on replacement. Self-votes are permitted
  by storage, but eligibility and automatic votes belong to beepd.

### Implementation contract and tests

- [x] 20a - PostVote set/get/delete and two-way lists, CLI and
  sequential integration tests. Maintainer reports success.
- [x] 20b - CommentVote equivalent operations and tests. Maintainer
  reports success, including PostVote counter isolation.
- [x] 20c - Concurrent mutations and graceful restart tests, verified
  after the 20d/20e fixes.
- [x] 20d - Automatic deadlock detection and native regression test.
- [x] 20e - Close request admission and drain admitted requests before
  closing BDB (root C-P0.003). Maintainer reports verification.
  Full database qualification remains Q4/Q5.
- [x] Existing relation-key/index patterns and stable request IDs.
  PostVote uses 0x90..0x94; CommentVote uses 0xa0..0xa4.
- [x] Read the old vote, affected target and affected author under
  one transaction. Calculate the delta from the old and new values;
  update the vote record, target totals and author totals together.
  Use DB_RMW for modified records. Validate the delta and prevent
  impossible counter underflow/overflow. Abort on any failure.
  Verified by source inspection; boundary fault injection remains Q4.
- [x] Preserve unrelated User fields, other target counters and
  moderation counters. Do not independently write derived statistics.
- [x] Add CLI tools using libbeepdb_client.a and test scripts in
  check-beep. Preserve the existing errno and output conventions.
- [x] Test insert, readback, duplicate/replacement, identical vote,
  vote reversal, removal, missing references, invalid values,
  pagination and deleted continuation keys in both directions.
- [x] Test votes from several users on several targets and verify
  exact target and author totals. Cover different authors and self-votes.
- [x] Test failed target/voter deletes while votes exist and ensure
  tested records/counters are unchanged after rollback.
- [x] Test simultaneous votes on the same target, different targets
  by the same author, and concurrent replacements/removals. Handle
  explicit retry outcomes according to the agreed semantics; do not
  retry uncertain transport failures blindly.
- [x] Verify a graceful restart preserves votes, indexes and totals.
  vote_persistence.sh checks before/after state and subsequent mutations.
- [x] Maintainer verification through 20e; source changes are present
  on master at 89ddefc3a7a7d68f287cd95ff508c26190cbabc5.

20c source baseline: c71f80143b10a582bb33679ee4b95adba2465f4e.
The parallel suite has bounded retries for CLI_RETRY and runs under
run-tests.sh's 60-second timeout. It does not retry other failures.
The first 20c run ended with SIGSEGV in __db_refresh during database
shutdown, while PostVote and CommentVote workers waited for BDB locks.
This confirms overlapping shutdown and database use, but not the exact
lock cycle or original timeout. Patch 20d enables DB_LOCK_DEFAULT;
20e closes admission and drains admitted requests before teardown.
Do not treat a graceful restart as a crash-recovery test.

## 3. Remaining database implementation

The following numbering continues the patch/milestone sequence.
Break a large milestone into small independently testable patches
rather than changing unrelated components in one step. All new
operations should have public API contracts, CLI coverage, database
integration tests and explicit counter/reference invariants.

### Content and moderation

- [ ] 21 - Tags and PostTag. Tag CRUD with unique name lookup;
  list posts by tag and tags by post. Update Tag.posts with attachment
  insertion/deletion. Define tag naming/normalization at the proper
  layer. Test restrictive deletion and rollback of counters.
- [ ] 22 - PostModeration and CommentModeration. Unique target /
  moderator pairs, insert/update/delete and reverse lists. Define
  reason and score semantics, positive/negative counters and atomic
  consumption of expiring modpoints. Decide replacement/refund rules.
- [ ] 23 - PostMetamoderation and CommentMetamoderation. Unique
  moderation/user pairs, verdict rules and fair/unfair accounting.
  Update the moderation and affected User statistics together.
  Keep popularity votes and moderation-quality scores independent.
- [ ] 24 - PostReport and CommentReport. CRUD, lists and explicit
  report resolution. Verify that sub_id matches the target's Sub;
  update resolver, resolution and resolved time together.
- [ ] 25 - ModerationLog. Append explicit actions with consistent
  target references and queryable history. Decide immutable fields,
  retention and whether logged operations require atomic log writes.
  Avoid casual deletion of historical actions.

### User-facing relations and communication

- [ ] 26 - SavedPost and SavedComment. Composite relations, lookups,
  lists in both directions, deletion and CASCADE tests.
- [ ] 27 - IgnoredUser. Owner/target relations, expiry and flags;
  list and delete operations. Expiration and visibility policy remain
  with beepd.
- [ ] 28 - Message. Sender/recipient, optional parent and thread
  integrity; list inbox/outbox, atomic read and independent deletion
  flags. Define participant consistency for replies and retention.
- [ ] 29 - Notification. Creation, query by recipient, read/update,
  deletion and optional actor/content/message references. Define
  deduplication and which application actions create notifications.

### Media

- [ ] 30 - MediaBlob. Unique SHA-256 lookup, publication status,
  references, staged local file storage, duplicate handling and
  verification of bytes versus metadata.
- [ ] 31 - Media. Individual uploads, ownership, local filenames
  and atomic MediaBlob reference accounting. Define deletion and
  list operations without confusing an upload with its shared blob.
- [ ] 32 - PostMedia and CommentMedia. Attachment operations and
  order/caption updates, atomic Media.references accounting, reverse
  lookup and deletion restrictions.
- [ ] 33 - MediaScan. Pending-work lookup, claim/retry semantics and
  model/version-specific analysis records. Separate scan result
  from publication decision.
- [ ] 34 - MediaReview. Human review history, reviewer references
  and explicit approval/quarantine/rejection transitions. Ensure
  unapproved content cannot become publicly readable. Define lawful
  handling and retention for suspected illegal material.

### Application policy deferred until beepd

- [ ] Permission bit assignments, global and local restrictions,
  ghosting and moderation eligibility/expiry.
- [ ] Recommendation/invitation workflow and trust assessment.
- [ ] Karma/ranking calculations from raw statistics; no fixed
  formula stored in the database until policy is decided.
- [ ] Account/profile preferences and other optional user-facing
  attributes; determine whether the existing User record suffices.
- [ ] Media processing/review service and background-work allocation.

## 4. Final database qualification before beepd

These are first-class deliverables. The database is not qualified
merely because every entity has CRUD functions.

### Q1 - beepdb_check (independent verifier)

- [ ] Design a read-only offline verifier with an explicit consistency
  model. A stopped service/consistent database snapshot is simplest;
  do not open a live environment carelessly. No automatic repair in
  check mode. Report failures and return a nonzero exit status.
- [ ] Verify primary key/record agreement, valid sizes, string
  termination, optional/required foreign keys and unique constraints.
- [ ] Independently derive expected secondary keys from primary records.
  Compare both directions: missing entries, wrong entries, extra or
  stale entries, duplicate/unique violations. Do not merely trust the
  same secondary-index lookups used by ordinary CRUD.
- [ ] Verify recommendation ancestry, same-Post comment parents,
  absence of cycles, message/thread rules and report target agreement.
- [ ] Recompute User activity/vote/moderation counters, Post and
  Comment vote/moderation totals, Tag.posts, Media.references and
  MediaBlob.references. Include all zero-count records. Report precise
  object IDs and expected/actual values.
- [ ] Verify sequence state is consistent with IDs already allocated;
  preserve high-water marks rather than infer next ID from live rows.
- [ ] Verify referenced media files exist, sizes and hashes match,
  and publication/quarantine states are coherent. Report orphan files
  separately; do not delete them automatically.
- [ ] Test the verifier using deliberately inconsistent disposable
  fixtures. Ensure it detects missing/wrong indexes and counters, not
  just an already-consistent database. Consider a separate explicitly
  authorized repair/rebuild tool after check is reliable.

### Q2 - Logical import/export

- [ ] Define a versioned portable logical format, independent of BDB
  page format, host byte order, native record padding and C ABI.
  Reuse typed serializers where suitable, but define a stable file
  format rather than simply dumping live request traffic.
- [ ] Define snapshot consistency, explicit manifest/schema versions,
  stable ordering, counts, checksums and inclusion of media bytes.
- [ ] Preserve primary keys, optional references, timestamps, ancestry,
  relation keys and sequence high-water marks. Normal add allocates a
  new ID; use a distinct trusted import/restore path for fixed IDs.
- [ ] Import into a new staged environment, rebuild derived indexes
  from primary records, verify or recompute derived counters, and
  validate with beepdb_check before activation. Do not partially
  replace a production database on a failed import.
- [ ] Define foreign-key dependency order (including parent chains),
  reject invalid/cyclic references, unknown format versions and
  corrupt/truncated input. Ensure failures leave the original intact.
- [ ] Round-trip tests: export/import/export, compare logical records,
  all indexes and totals; include sparse IDs, deleted highest IDs,
  maximum fields, UTF-8 bytes and media. Verify future ID allocation.
- [ ] Document backup, restore, format migration and handling of
  sensitive exports. Test restore, not just export success.

### Q3 - Explicit account and content lifecycle

- [ ] Design user contribution deletion and anonymization/reassignment
  as explicit operations, distinct from user_delete.
- [ ] Decide behavior for invitation ancestry, blocks, moderation
  history, votes, messages and owned media when an account is removed.
  Preserve restrictive FKs until dependent records are handled.
- [ ] Preserve the comment tree when content removal should leave a
  tombstone or anonymous contribution. Do not silently erase replies.
- [ ] Update affected counters atomically. For large operations, define
  a bounded resumable workflow and recovery contract if a single
  transaction would be unsuitable. Maintain invariants at every step.
- [ ] Verify anonymization/retention beyond account identifiers,
  including content, metadata, logs and backups. Beepd chooses policy.

### Q4 - Concurrency, recovery and durability

- [ ] Verify startup/shutdown lifecycle. Stop accepting requests,
  drain active workers and close storage in the correct order. Check
  transaction ownership on every failure path.
- [ ] Exercise simultaneous adds/deletes and competing record changes,
  including counter updates, unique keys, foreign keys and cursors.
  Test multi-record lock ordering and explicit retry behavior.
- [ ] Qualify BDB deadlock detection/timeouts and the production
  locking policy. 20d configures DB_LOCK_DEFAULT. The native and Vote
  parallel regression tests are covered by maintainer verification;
  lock timeout policy and broader contention tests remain open.
- [ ] Decide production durability settings. The current environment
  sets DB_TXN_WRITE_NOSYNC; a graceful restart is not proof of
  power-loss durability. Establish the acknowledged-write guarantee.
- [ ] Test abrupt termination at controlled transaction boundaries,
  restart/recovery, rollback and committed data under the chosen
  durability contract. Distinguish process-crash recovery from OS or
  power failure. Use disposable test data and run beepdb_check after
  recovery. Add fault injection for begin/put/commit/abort failures.
- [ ] Test file/DB consistency and interrupted uploads/collection
  separately from ordinary BDB transactions.

### Q5 - Full validation and performance

- [ ] Run all test suites in debug, release and sanitizer builds;
  explicitly run Beep tests with BUILD=release and BUILD=san (the
  default top-level check-beep is debug only). Include Clang/TSan
  where supported. Inspect actual output and sanitizer diagnostics.
- [ ] Stress-test millions of records, many persistent clients,
  mixed CRUD/list/vote workloads and randomized operations. Verify
  exact counters/indexes afterwards with the independent verifier.
- [ ] Measure throughput, latency distributions and scaling by
  connection/worker count. Separate connection setup from steady-state
  operation. Measure read/write mixes, contention and durability cost.
  Record hardware, compiler, DB settings and dataset sizes.
- [ ] Evaluate bounded page memory, connection pools, long-running
  requests and resource use. Tune only after measurements.
- [ ] Verify operational transport, listener isolation and access
  control before production deployment. Current tests use local TCP.
- [ ] Perform a new full Codex Cloud review of the actual revision:
  contracts, lifecycle, correctness, transactions, error paths,
  concurrency, build/install and real test results. No code changes
  from the review without maintainer approval.

## 5. Open cross-cutting work

These items must not disappear merely because a new module passes its
CLI tests. They are verification/design tasks, not all confirmed bugs.

- [ ] Reconcile user_add accepting caller-supplied aggregate statistics
  with the planned derived-counter invariant. Existing tests exercise
  that behavior. Decide a migration and separate trusted import path.
- [ ] Review cbuf/connection/gensocket failure propagation and errno
  ownership. Maintain the public client contract and zero-length
  read/write regression coverage. Review malformed and partial input.
- [ ] Define persistent schema migration/versioning and future body
  length requirements before storing valuable real data. Existing
  native record/key representation is not portable.
- [ ] Review repeating transaction/cursor/CLI patterns. Consider small
  shared helpers or the maintainer's metacoder if repetition warrants
  it. Avoid a disruptive framework rewrite during working CRUD work.
- [ ] Verify Qt/C++ client compilation when first needed; C++ linkage
  guards alone do not guarantee all Meta headers are compatible.
- [ ] Reconcile the original Highlander Codex review backlog with the
  current source. The earlier consolidated highlander_codex_TODO.md
  remains a separate backlog; do not mark findings resolved without
  rechecking. Some build findings were addressed by the unified
  Makefile. Review remaining Meta/HTTP integration fixtures and tests
  as well as Beep-specific findings.
- [ ] Audit third-party licensing and deployment/distribution terms
  before distributing a proprietary product, including Berkeley DB.

## 6. Start beepd only after qualification

- [ ] Define the beepd application API and libbeep_client.a around
  the existing cbuf transport, with a persistent pool of DB clients.
- [ ] Define complete application workflows (account invitation,
  community creation, posts, comments, votes, moderation, media).
  Keep authorization and presentation out of storage CRUD.
- [ ] Implement application service and test it independently with
  standalone C clients before the web presentation layer.
- [ ] Implement highlanderd integration and any Qt monitoring tools.
  Use the existing tested database API, not direct BDB calls.

## 7. Working-session handoff

At each session boundary:

- Record the latest tested commit or tree and what was actually run.
- Mark completed milestones only after the maintainer's real test run.
- Record failures, unresolved decisions and changes in DESIGN.md.
- Keep TODO.md current; do not copy old resolved issues forward.
- Do not commit or push without explicit permission.

Suggested instruction for a fresh agent/chat:

    Continue Beep development in bjornaugestad/highlander.
    Read AGENTS.md, beep/DESIGN.md, beep/schema.md and beep/TODO.md.
    Inspect current master. Start with the first outstanding task.
    Preserve existing API conventions and design decisions.
    Provide small git-apply-compatible patches and tests.
    Do not commit or push. State precisely what was verified.
