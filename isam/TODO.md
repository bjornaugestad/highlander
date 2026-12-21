# Highlander ISAM TODO

Read [AGENTS.md](../AGENTS.md) and [MANIFEST.md](MANIFEST.md).
Start at **ISAM-01**. This is a work plan. All tasks are open.
Keep task IDs stable. When closing a task, record what was checked
and where to find the evidence.

## ISAM-01  Extract the C-ISAM 7.2 file formats

Use the [7.2 manual][manual]. Open [Appendix D][formats] first.
Printed pages D-1 through D-12 are PDF pages 325 through 336,
counting the cover as page 1. Work from the tables and figures.
Check column alignment and footnotes against the rendered pages.

- [ ] Create `CISAM-7.2-FORMAT.md`. Record the manual edition and URL.
      Give each layout a stable ID. For every field capture offset,
      width, encoding, meaning, conditions and source page. Preserve
      symbolic sizes and repeating groups. Flag gaps and conflicts.
- [x] D-1 to D-4. Map index node types, dictionary, key descriptions,
      root references, key parts, flags and metadata.
- [ ] D-5 and D-7. Trace a variable-length record from its data slot
      to the remainder page and slot. Cover fixed records, deletion,
      valid length, allocated space and continuation pointers.
- [ ] D-6. Map B+ tree entries and both free lists. Check the free-list
      table against pp. 2-23 to 2-24. It mentions key compression.
      Flag the ambiguity before assigning meanings to those fields.
- [ ] D-7 to D-8. Separate the index node for audit configuration
      from the audit records and their before/after images.
- [ ] D-9 to D-12. Catalogue transaction headers, record types and
      payloads. Distinguish persisted fields from recovery structures
      held in memory. Check width assumptions against Appendix F.
- [ ] Cross-check chapters 1, 2, 3, 5 and 6. Account for every table
      and figure in D. Flag any layout that cannot be decoded from
      the evidence. Keep proposed Highlander changes out of this file.

## ISAM-02  Extract testable requirements

- [ ] Create `REQUIREMENTS.md` in structured Markdown. Use a stable
      ID as each heading and the same field names throughout.
      Keep a coverage list by manual section, including omissions.
- [ ] Chapters 1 to 3. Extract record access, key definitions, types,
      ordering, duplicate handling, partial keys and cursor movement.
- [ ] Chapters 4 to 6. Extract locking, transaction boundaries,
      rollback, recovery, flushing, identifiers and audit behaviour.
- [ ] Chapter 8 and appendices C and F. Inventory each call, option,
      result, error and side effect. Track current record, record
      number and record length independently. Use chapter 7 examples
      to derive tests. Identify assumptions about global state.
- [ ] Appendices A, B and E. Inventory utilities including `bcheck`,
      collation, administration and migration requirements.
- [ ] Record Highlander-specific requirements separately by origin.
      Review coverage and assign a decision to each item. Link each
      accepted requirement to a test with an observable result.

Example entry for the extraction pass

    ### CIS72-CUR-001
    Source: 8-68, iswrite
    Rule: A successful iswrite preserves the current record.
    Given: A is current and B is a valid new record.
    When: Insert B with iswrite and read the current record.
    Expect: The read returns A.
    Decision: pending
    Test: write_preserves_current

Capture the new record number and index updates as separate rules.
Use decision values `pending`, `adopt`, `adapt`, `defer` or `omit`.
For adaptations, keep the source rule and link the new contract.

## ISAM-03  Decide the first Highlander contracts

- [ ] Decide API and file compatibility independently. Define handles,
      errors, record identity, key comparison and cursor lifetime.
- [ ] Document format versioning, integer widths, byte order, space
      reuse and metadata ownership. Evaluate a separate `.var` file.
- [ ] Define the `io_ops` contract for short I/O, errors and flushing.
      Specify the visibility and durability of a multi-file commit.
- [ ] Decide read isolation, writer serialization and multiprocess
      locking. Specify WAL ordering and the recovery boundary. List
      each departure from C-ISAM with its reason in `DESIGN.md`.

## ISAM-04  Build and test the standalone library

### First milestone: persistent fixed-length records

Store a record, close the file and environment, terminate the
process, then reopen from a separate process and read the exact
bytes by record ID. This milestone does not promise crash recovery.
Reject unsupported index definitions and variable-length schemas
rather than silently ignoring them.

- [x] 0015: Positional I/O callback contract and dispatch tests.
      Test full, short, zero and failed transfers.
- [x] 0016: POSIX backend file lifecycle and off_t offsets.
      Test missing files, exclusive creation, close and reopening.
- [x] 0017: POSIX positional transfers, file size and sync.
      Test short reads, EOF, sparse files beyond 4 GiB, reopen,
      and deterministic size and sync callback failures.
- [x] 0018: Exact transfers and deterministic fault injection.
      Test partial progress, repeated EINTR, zero progress,
      terminal errors and offset overflow. Use int fd internally.
- [x] 0019: Approve and document the data file format.
      Byte layout and acceptance cases are in DESIGN.md,
      section "Fixed-length data file, format version 1 (0019)".
- [x] 0020: Encode and validate persistent metadata.
      Test exact header bytes, multibyte lengths, truncated headers,
      invalid fields, reserved bytes and conversion overflow.
- [x] 0021: ISAM file create, open and close.
      Verify the 128-byte persisted header, duplicate and unsupported
      create, partial slots, reopen, and metadata I/O failures.
- [x] 0022: Insert fixed-length records.
      Verify exact slot bytes, consecutive IDs, append after reopen,
      short writes, size failure, offset overflow and partial slots.
- [x] 0023: Simplify path construction and permit nested paths.
      Test repeated separators, dot, dot-dot and missing parents.
- [ ] 0024: Retrieve records by ID.
- [ ] 0025: Test persistence across independent processes.

B+ trees, update/delete, slot reuse, variable-length records,
locking and transactions are separate milestones.

- [ ] Add embedded tests to the existing build. Start with memory,
      file and failing I/O. Reopen files and compare exact bytes.
- [ ] Test fixed records, CRUD and slot reuse. Add variable records
      and test growth, shrinkage and reuse across reopen.
- [ ] Force B+ tree splits, merges and root changes with tiny pages.
      Compare lookups and scans with a sorted reference after each
      change. Test duplicate rejection in a secondary index.
- [ ] Build the checker alongside the tree. Verify page ownership,
      free lists, record references and index contents both ways.
      Inject damage. Confirm check mode leaves every file unchanged.
- [ ] If indexes are rebuildable, remove the index on a test copy.
      Rebuild and compare all records, variable bytes and ordered
      scans with the original. Include duplicate secondary keys.

## ISAM-05  Qualify transactions and operations

- [ ] Inject failures at log, sync, publish and checkpoint boundaries.
      Reopen and recover twice. Verify atomicity across files and
      survival of acknowledged commits. Exercise rollback and reuse.
- [ ] Run concurrent readers and writers, then multiple processes.
      Include writer death. Check visibility and lost updates.
- [ ] Restore a backup into a clean directory and compare records
      and indexes. Test replication restart at a known commit.
- [ ] Run debug, release and sanitizer tests. Measure throughput and
      commit latency under documented durability settings.

## ISAM-06  Integrate with Beep

- [ ] Exercise parallel `user_add()` and `user_get()` through the
      existing service API. Plan migration and rollback separately.
- [ ] Test `meta_process` startup failure, checkpoint failure and
      SIGTERM. Drain workers before closing the database.
- [ ] Track full-text indexing and media handling above ISAM.

[manual]: https://publib.boulder.ibm.com/epubs/pdf/7897b.pdf
[formats]: https://publib.boulder.ibm.com/epubs/pdf/7897b.pdf#page=325
