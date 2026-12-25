# Highlander ISAM project plan

The target is a standalone C17/POSIX library. An application defines
records and keys, chooses an access path and calls record operations.
The library maintains the indexes and makes changes across files
durable as one transaction. A restored database must pass the same
checks as a live database at the corresponding commit.

This is a proposed delivery order. [TODO.md](TODO.md) tracks tasks,
[REQUIREMENTS.md](REQUIREMENTS.md) defines acceptance tests and
[DESIGN.md](DESIGN.md) records decisions. Keep their IDs. Update
[MANIFEST.md](MANIFEST.md) with evidence as each stage closes.

## Starting point (0051k7a1 and the 0051k7b patch)

Fixed-length CRUD, physical scans, persistent schemas, application
IDs, shared worker access and offline paired checks work. Private
B+ trees support search, insertion, splits, deletion and contraction.
0051k7b changes allocation and checking together. It reserves two
permanent stack tops and requires fresh development files.

Three small calls expose the remaining distance to an application.
At this baseline isam_cursor_find() returns ENOSYS, insertion into
an indexed file returns ENOTSUP and isam_tx_begin() returns ENOSYS.
A worker latch protects one operation. It cannot undo a failed write
or protect a decision made several calls earlier.

## 1. Establish the reference workload (0051k7c, k8, k9, n)

1. Repeat the 510/511 and 1021/1022 transitions under contention
   and injected I/O failures. Drain, refill, reopen and run bcheck.
   Compare calls and latch times with 0051k6 on the same machine,
   filesystem, seed, worker counts and sync policy.
2. Put a small CRUD example and a Beep schema in examples/. Use the
   public API only. Keep an independent model of users and comments.
   Extend this workload at each stage without linking Beep into ISAM.
3. Evaluate ID blocks separately. Persist the high watermark before
   issuing IDs. Keep single-ID allocation if the gain is small.
   Run seeded worker tests, Helgrind and TSan where supported.

Finish when the model agrees after reopen, independent tables still
make progress and the measurements are reproducible. An optimization
can be declined without delaying indexed access.

## 2. Read through an index (0052)

Decide key lengths for text, binary and partial searches, comparator
binding on reopen, first-read positioning and cursor lifetime. Define
which locks survive cursor close before binding cursors to transactions.
Use populated test fixtures until public indexed writes are ready.

Find user boa by username. Read a batch in (user_id, comment_id)
order. Close the cursor, delete the last returned comment and resume
strictly after the saved pair. Stop at the next user. Check missing
keys, duplicates spanning leaves, reverse scans and reused pages
against a sorted model. Preserve physical scans. Specify what a
concurrent change between batches can do to the result.

## 3. Make indexed CRUD safe (0053, 0051m, HI-IDX-004/005)

Decide the rollback boundary and the outcome of a standalone write
first. Implement indexed mutations behind the existing public guard
if necessary. Keep that guard until the failure rules below hold.

1. Insert, change keys and delete by record ID. Check every unique
   constraint before mutation. A collision in the last index must
   leave the record and all earlier indexes intact. Delete only the
   matching ID from a duplicate run.
2. Extend bcheck in the same patches. Derive expected entries from
   live records and check each stored entry back against its record.
   Compare complete scans after splits, contraction and slot reuse.
3. Inject a failure after each successful component write. Complete
   rollback or block ordinary access across handles before another
   worker can observe partial state. Preserve the first error.
   Test reopen and failed undo. If safe reopening requires recovery,
   defer public enablement until stage 5.

The application test adds an index without changing its CRUD calls.
Run it with several handles and compare all results with the model.

## 4. Establish the recovery inputs (ISAM-04)

1. Build an offline index rebuild from a consistent data file,
   persisted definitions and the required comparators. Reconstruct
   free lists and trees. Remove .idx on a copy, rebuild, run bcheck
   and compare records, ID state and every sorted scan. Repeat after
   interrupting the rebuild. Do not require identical page numbers.
2. Review HI-VAR-001 through 007 before implementation. Keep indexed
   bytes in the fixed prefix. Store tails in .var under the same
   ownership as .dat and .idx. Select header CRC parameters and
   independent test vectors. Extend bcheck with each format change.
3. Repeat growth, shrinkage, relocation and reuse across reopen.
   Rebuild .idx again and compare every tail byte. A missing .var
   containing live data requires recovery from an authoritative copy.

This order exercises both record layouts before freezing the log
format. Fixed-length transaction experiments can start earlier.

## 5. Deliver transactions and restart together (ISAM-05)

Implement in small independently tested steps. Start with one fixed
record, then two files, then indexed and variable-length changes.
Repeat the earlier failure tests at each step.

1. **Isolation.** Use transaction-owned file locks on demand as the
   0051h baseline. Allow disjoint writers. Test sole-reader promotion,
   opposite lock order, EAGAIN and rollback before retry. Protect
   reads by default. Explicit dirty reads must preserve earlier locks.
   Race a username change with an insert of a collating-equal key.
2. **Write ordering.** Decide immediate versus deferred updates,
   standalone writes and uncertain commit reporting. Start from
   one ordered WAL per environment with private worker preparation.
   For immediate updates force undo information before overwriting
   authoritative bytes. Force the required WAL prefix through commit
   before acknowledging success. Do not blindly retry an uncertain
   commit. Test short writes, full disk and failed synchronization.
3. **Rollback.** Restore records and derive keys from record images.
   Preserve previously issued IDs. Test moving tails, reused slots
   and root changes. Roll back a user and comment together after a
   failure between files. Verify that unrelated commits survive.
4. **Checkpoint A.** Stop admitting writers, drain active writers
   and cover ID changes too. Sync the log and changed files before
   publishing a durable checkpoint. Preserve the previous recovery
   boundary on failure. Retain log data still needed by backups.
5. **Restart.** Recover exclusively. Restore authoritative state
   first. Rebuild only affected files if the set since checkpoint
   is provably complete. Otherwise verify and rebuild all. Interrupt
   recovery, restart and recover twice. Compare against committed
   history and run bcheck before returning files to service.

Kill the owner before and after commit, during checkpoint and during
rebuild. Every acknowledged commit must survive. No transaction may
leave half a cascade. An unacknowledged commit may already be durable.
Model that outcome explicitly. Process termination alone does not
simulate lost unsynced writes. Test those separately.

## 6. Qualify the standalone release (ISAM-05)

1. Take a consistent online backup during multi-file commits. Pause
   a snapshot check while independent writes proceed. Restore into
   a clean environment and verify one committed point across files.
   Test old backups and the policy for avoiding application ID reuse.
2. Freeze writes across existing and new handles while readers
   continue. Test writer drain, maintenance exclusion, owner death
   and handover. Document which operations require exclusive access.
3. Review the exported API, errors, ownership, format versions and
   recovery instructions. Compile public examples against the library.
   Run make fullcheck, worker stress and the crash and restore suite.
   Record seeds, tool limitations, throughput, commit latency and
   recovery time under stated durability settings.

Recommend release when these checks pass on the supported platforms
and an operator can restore and verify a backup using the documented
procedure. Record unresolved limitations before tagging.

## 7. Validate Beep separately (ISAM-06)

Run bdb_client against beepdbd. Exercise parallel user creation,
comment pagination, cascading deletes and vote counts. Check startup,
schema mismatches, SIGTERM and restart. Rehearse migration with the
old environment read-only. Compare both copies before switching and
define how to return to the old service before accepting new writes.
Authorization, moderation and schema conversion stay in Beep.

## Scope and working method

Review secondary index creation and removal on populated files before
freezing the API. Decide whether Beep needs them in the first release.
Track utilization reports, optional scrubbing, import/export and
replication separately. Revisit finer transaction locks and group
commit only with measured contention and equivalent durability.

For each change start with the C-ISAM manual, separate documented
behavior from inference, agree on deviations and write a failing
test. Ship format changes with their checker and fixtures. Keep
routine checks short and run the full matrix at milestones.
