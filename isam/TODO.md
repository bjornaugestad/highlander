# Highlander ISAM TODO

Read [AGENTS.md](AGENTS.md) and [MANIFEST.md](MANIFEST.md).
See [Start here](MANIFEST.md#start-here) for the handoff.
Finish indexed CRUD on one table before users and comments, then WAL.
See Fixed stack tops in DESIGN.md for the implemented format.
ISAM-01 and ISAM-02 continue incrementally with each feature.
Completed tasks are checked; unchecked tasks are open.
Keep task IDs stable. When closing a task, record what was checked
and where to find the evidence.

## ISAM-01  Extract the C-ISAM 7.2 file formats

Use the [7.2 manual][manual]. Open [Appendix D][formats] first.
Printed pages D-1 through D-12 are PDF pages 325 through 336,
counting the cover as page 1. Work from the tables and figures.
Check column alignment and footnotes against the rendered pages.

- [x] Create `CISAM-7.2-FORMAT.md`. Record the manual edition and URL.
      Give each layout a stable ID. For every field capture offset,
      width, encoding, meaning, conditions and source page. Preserve
      symbolic sizes and repeating groups. Flag gaps and conflicts.
- [ ] D-1 to D-4. Independently recheck the existing extraction in
      CISAM-7.2-FORMAT.md. Map node types, dictionary, key descriptions,
      root references, key parts, flags and metadata.
- [x] D-5 and D-7. Trace a variable-length record from its data slot
      to the remainder page and slot. Cover fixed records, deletion,
      valid length, allocated space and continuation pointers.
- [x] 0037: Transcribe D-6 B+ node fields and unresolved encodings.
      See CIS72-BTREE-NODE and the existing CIS72-FREE-NODE.
- [ ] Resolve unknown pointer and compression layouts if further
      evidence becomes available. Review both free-list encodings.
- [ ] D-7 to D-8. Separate the index node for audit configuration
      from the audit records and their before/after images.
- [ ] D-9 to D-12. Catalogue transaction headers, record types and
      payloads. Distinguish persisted fields from recovery structures
      held in memory. Check width assumptions against Appendix F.
- [ ] Cross-check chapters 1, 2, 3, 5 and 6. Account for every table
      and figure in D. Flag any layout that cannot be decoded from
      the evidence. Keep proposed Highlander changes out of this file.

## ISAM-02  Extract testable requirements

- [x] Create `REQUIREMENTS.md` in structured Markdown. Use a stable
      ID as each heading and the same field names throughout.
      Keep a coverage list by manual section, including omissions.
- [x] 0037: Extract chapter 2 into CIS72-IDX-001 through 019.
      Prose acceptance cases only. Decisions remain open.
- [x] 0041b1: Inventory the [1985 X/Open calls](doc/XOPEN-ISAM.md)
      and document the insertion test for CIS72-CUR-001.
- [ ] Check [D010](doc/README.md) independently. Compare both editions,
      C-ISAM 7.2 and Highlander in doc/COMPATIBILITY.md. Start with
      key ordering, duplicate handling and cursor position. Mark unknowns.
- [ ] Review semantic differences before adopting new requirements.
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

See CIS72-CUR-001 in REQUIREMENTS.md for the conflicting iswrite
statements. Do not infer cursor behavior from isrecnum.

Capture the new record number and index updates as separate rules.
Use decision values `pending`, `adopt`, `adapt`, `defer` or `omit`.
For adaptations, keep the source rule and link the new contract.

## ISAM-03  Decide the first Highlander contracts

- [x] Decide API and disk compatibility independently. Define the
      initial ADT lifecycle, status_t, ids and size/offset types.
- [x] Document the version 1 data format and byte order.
- [x] Define current io_ops short I/O, error and sync contracts.
- [ ] Define remaining handle/error contracts, comparisons and cursor
      lifetime. Record any future change to the current no-ID pairing policy.
      Review the 0051j8 .var layout. Define multi-file commit durability.
- [ ] Specify WAL ordering and the recovery boundary. See 0051h
      for read and promotion rules. Explain departures from C-ISAM
      in `DESIGN.md`.

## ISAM-04  Build and test the standalone library

- [x] 0034: Add make sanitize and make valgrind for the full suite.
      See MANIFEST.md for build isolation and runtime dependencies.
- [x] 0035: Standalone release benchmark for fixed-length CRUD, bcheck
      and physical scans. See MANIFEST.md for the workload and smoke
      test. No library instrumentation. Use external tools for counts.
- [x] 0036: Record the 0035 baseline in PERFORMANCE.md (60 timings).
- [ ] After B+ indexes and transactions work, repeat measurements
      under comparable conditions before considering optimizations.

### First milestone: persistent fixed-length records

Store a record, close the file and environment, terminate the
process, then reopen from a separate process and read the exact
bytes by record ID. This milestone does not promise crash recovery.
Reject unsupported index definitions and variable-length schemas
rather than silently ignoring them.

- [x] 0001-0014: Public API scaffold, standalone build/test harness,
      lifecycle and assertion rules, schema and composite key parts.
      Evidence: isam.h, isam_env.c, isam_schema.c and their tests.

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
- [x] 0024: Retrieve records by ID.
      Test IDs 1 and 2, reopen, absent ID (ENOENT), invalid slot state
      (EIO), corrupt geometry, short reads, unexpected EOF and injected
      I/O errors and untouched bytes beyond the record (0051k8a3).
      Read only through io_ops. No explicit transaction is required.
- [x] 0025: Test persistence across independent processes.
      Use a real C struct and separate writer/reader processes, with
      the writer exiting before the reader opens. Compare the bytes
      and record IDs. Evidence: check_persistence(), persistence_write()
      and persistence_read() in isam_test.c; GCC debug/release and
      ASan/UBSan (leak detection disabled). No crash or power-loss
      guarantee implied.

### After the first milestone

Review the next step with the maintainer. The following is an
ordered proposal, not approved new file formats or patch numbers.

- [x] 0026: Implement read-only data-file checking and corruption tests.
      Validate header, geometry and every slot state through io_ops.
      Test short reads, EINTR, injected errors and unchanged bytes.
- [x] 0027: Add a standalone bcheck utility using isam_check().
      Test exit codes, diagnostics, invalid arguments and unchanged files.
- [ ] Review a read-only public file-open mode. The checker already
      has an internal read-only backend mode.
- [x] 0028: Replace fixed-length record payload in place.
      Test unchanged geometry and adjacent records, reopen, short writes,
      invalid IDs and state, I/O failures and partial payload writes.
- [x] 0029: Delete fixed-length records using state 0. See 0051g
      for the revised payload policy.
- [x] 0030: Define and implement slot reuse. Extract 1-37, 2-23 to
      2-24, D-2 and D-6 before settling the allocator. Add and review
      the relevant requirements, compare strategies, agree on stale
      record ID semantics, then test and implement.
      - [x] 0030a: Dictionary codec and independent byte fixtures.
      - [x] 0030b: Index file create/open/close and metadata checks.
      - [x] 0030c: Page allocation and free-page list.
      - [x] 0030d: Disk-backed free-record stack.
      - [x] 0030e: Integrate slot reuse with record CRUD.
      - [x] 0030f: Extend bcheck and test data/index consistency.
- [x] 0031: Checkpoint after 0030f. Review implemented allocation,
      capture physical-access rules and flag the iswrite ambiguity.
      Evidence: REQUIREMENTS.md coverage and DESIGN.md review notes.
      ISAM-01 and ISAM-02 continue incrementally.

### Physical access

- [x] 0032 (ISAM-03): Reserve 0 for physical order and 1 for the
      optional primary. See CIS72-ID-001 and check_schema_indexes().
- [x] 0033 (ISAM-03): Physical cursor lifecycle, positioning, EOF,
      independent cursors, live reuse, read failures and corruption.
      Evidence: check_physical_cursors(), check_cursor_reads() and
      check_cursor_damage(). Callers still serialize access.
      Constant space per cursor. Scans issue no writes to either file.

### Next milestone: B+ indexes

The sequence is provisional. Split work into subpatches as needed.
Each change needs failing tests before implementation. Review new
contracts and on-disk layouts before coding. Include read-only
bcheck coverage and corruption tests with each persistent structure.

- [x] 0038: Review key types and localized order. See CIS72-TYPE-001
      through 005, CIS72-GLS-001 through 005 and HI-KEY-001/002.
- [x] 0039: Per-part ASC/DESC in schema definitions (HI-KEY-003).
      See check_schema_key_directions() and check_schema_index_parts().
- [x] 0040: Extract raw parts in descriptor order. See HI-KEY-004,
      check_key_length(), check_key_extraction() and check_key_bounds().
- [x] 0041a: Compare byte strings and individual signed and unsigned
      parts. See HI-KEY-001/005 and check_key_comparison().
- [x] 0041b: Compare complete composite keys. See HI-KEY-006,
      check_composite_order() and check_composite_bounds().
- [x] 0041c: Private text callback with separate lengths, context and
      failure reporting. See HI-KEY-007 and check_text_comparison().
- [ ] Before composite text keys, decide field lengths, binding and
      collation scope. Test a later part breaking an equal-weight tie.
      Define identity and version checks before persistence.
- [x] 0042r2: Agree duplicate semantics and seek cases.
      See CIS72-DUP-001, HI-KEY-008 and DESIGN.md.
- [x] Adopt ID tie order, EEXIST and index-relative seek predicates.
- [x] Exercise the 0042 fixture in one leaf (0045).
- [x] Repeat the fixture across leaves in 0047 searches.
- [x] 0043a: DEF-1 slot codec and tests (HI-DEF-001).
- [x] 0043b: Integrate the 32 KiB .dat prefix, geometry and bcheck
      together. Replace the development format without a legacy reader.
- [x] 0043c: Persist complete schemas at creation. Validate on open
      and in bcheck. Block unsupported mutations on indexed files.
- [x] 0043d: Expose the file-owned schema. Test independent reopen,
      holes, optional primary, all slots, errors and damaged files.
- [ ] Review add/drop on populated files and temporary index lifetime
      before introducing operations that change the stored schema.
- [x] 0044a: Record the concurrency and administration contract in
      HI-CON-001 through HI-CON-005. Documentation only.
- [x] 0044a2: Narrow ownership to one process per environment.
      Record the first recovery strategy and the read-only contract.
- [x] 0044b: Specify leaf and internal layouts and capacity from
      C-ISAM 2-14 to 2-22 and D-6. Work through separator equality,
      duplicate runs, deletion and reuse. No concurrency code.
- [x] 0044c: Test and implement the BTREE-1 page codec.
      Check literal bytes, capacity boundaries, corrupt fields,
      unused space and unaligned buffers in debug and release.
- [x] 0045: Single-leaf order, insert and removal. Independent
      sorted in-memory model for randomized checks.
- [x] 0046: Internal nodes with inclusive upper bounds and the
      greater-than branch. See routing() and routing_model().
- [x] 0047: Read-only tree lookup, misses and boundary matches.
      See isam_tree_test.c for model and injected read failures.
- [x] 0048: Route tree inserts into non-full leaves. See insert_model(),
      full_leaf(), insert_failures() and reopen_insert().
- [x] 0049a: Median leaf split in memory. See manual_split() and
      splits() in isam_leaf_test.c.
- [x] 0049b: Insert separators and split internal nodes in memory.
      See new_median(), bad_promotion() and branch_positions().
- [x] 0049c: Track the path and propagate splits to ancestors.
      See isam_split_test.c for cascades, read errors and depth limits.
- [x] 0049d1: Validate one stable tree, including page ownership,
      exact bounds, leaf order and physical slot bounds.
- [x] 0049d2: Store 64 roots in IDX-DICT-2. Check page ownership
      across both lists and all trees in bcheck.
- [x] 0049e: Allocate the first root and persist splits and root growth.
- [x] 0049f: Exercise multilevel splits, reopen and I/O failures.
      See isam_growth_test.c and cascade_failures() in isam_split_test.c.
- [x] 0050a: Sequential leaf splits in index order (CIS72-IDX-011).
- [x] 0050b: Propagate the leaf decision through splitting ancestors.
      A median leaf split stays median even at the final child.
- [x] 0050c: Skip writes of unchanged pages. Verify write sets,
      faults, reopen and results against the ordered model.
- [x] 0050d: Report GCC line, function and branch coverage (ISAM-03).
- [x] 0050e: Review and explain coverage gaps by component.
      See [COVERAGE.md](COVERAGE.md) for the 0050d baseline.
- [x] 0050f: Add focused tests for reachable gaps.
  - [x] 0050f1: Free-list links, markers, counts and page ownership.
  - [x] 0050f2: Tree, dictionary and file size boundaries.
  - [x] 0050f3: Record reuse, cursors, IDs and I/O failures.
  - [x] 0050f4: Review remaining gaps after the focused tests.
    See [COVERAGE.md](COVERAGE.md) for the 0050f3 measurements.
- [x] 0050g: Exercise allocation and POSIX failures in isam_wrap_test.c.
- [x] 0051: Delete entries, repair ancestors and release empty pages.
      Defer general redistribution and merging until justified.
  - [x] 0051a: Lower bounds and remove children in one internal node.
  - [x] 0051b: Propagate a changed maximum from a surviving leaf.
  - [x] 0051c: Remove empty branches and release unlinked pages.
  - [x] 0051d: Contract and persist the root, verify page reuse.
  - [x] 0051e: Model mixed insertion and deletion across reopen.
  - [x] 0051f: Exercise I/O failures and corruption, review coverage.
- [x] 0051g: Leave deleted .dat payloads untouched, skip them during
      checks and reuse, and retain index zeroing.
- [x] 0051h: Review transaction ownership, concurrency and recovery
      before 0052. Record the file lock and read contracts. No code.
- [x] 0051i: Audit existing worker access and specify HI-MT-001
      through HI-MT-004. Documentation only. Keep WAL in ISAM-05.
- [x] 0051j: Add synchronized worker fixtures and deterministic
      allocation tests. Reproduce both failures with make mtprobe.
- [x] 0051j1: Add seeded mixed CRUD, per-worker logs, model replay
      and paired checks across reopen. Keep caller serialization.
- [x] 0051k: Share file identity and lifetime across worker handles.
      Test aliases, metadata validation and environment bookkeeping.
- [x] 0051l: Protect CRUD, physical cursor calls and ID operations.
      Replace the diagnostic schedule and caller mutex in 0051j
      with contention at the library operation boundary. Adapt 0051j1
      to observe ordering without serializing library calls externally.
      Test short transfers and progress on disjoint files.
      Race metadata validation against a paused append (HI-MT-001).
- [x] 0051j2: Force record stack page boundaries and page recycling.
- [x] 0051j3: Add cursor and ID workers and vary record sizes.
- [x] 0051j4: Exercise multiple tables in one environment. Mix CRUD,
      cursors, ID allocation and handle reopen in opposite table
      orders. Check each table independently. Pause a writer, force
      same-table contention and require CRUD and open/close elsewhere
      to finish before release. Report stalled workers and operations.
      Keep long runs optional. Test transaction conflicts separately
      once transaction locks exist.
- [x] 0051j6: Add optional seeded timing jitter to both mixed
      workloads at call and I/O boundaries. Keep controlled schedules
      and record selection independent of delay generation.
- [x] 0051j7: Report expected ENOENT by operation in mtstress and
      reconcile live, free and reused slots after reopen.
- [x] 0051j8: Document variable storage and acceptance tests.
      Review the candidate encoding before changing disk formats.
- [x] 0051j9: Specify instance ownership, diagnostics, retained
      failures and .var header CRC16. No runtime or format change.
- [x] 0051k2: Share read-only ownership or admit one read/write
      owner. Test aliases, independent instances, exec and bcheck.
- [ ] Reject shared open when recovery is required once a durable
      recovery indicator exists. Retain exclusive ownership during
      the temporary write freeze in HI-CON-006.
- [x] 0051k3: Report thread-local I/O diagnostics (HI-ERR-001).
      Preserve errno and primary context through cleanup.
- [x] 0051k4: Isolate I/O details by environment and thread.
      Save the original errno and cover both dimensions (HI-ERR-001).
- [x] 0051k5: Document the WAL and checkpoint direction. Profile
      worker I/O and latch acquisition (HI-PROF-001).
- [x] 0051k6: Compare sync modes, latch hold times, latency
      percentiles and mixed CRUD scaling (HI-PROF-002).
- [x] 0051k7a: Specify fixed stack tops and HI-IDX-006. Design only.
- [x] 0051k7b: Implement IDX-DICT-3, IDX-RECORD-2 and IDX-FREE-2
      with paired bcheck. See isam_test.c for geometry and ownership,
      isam_stack_test.c for reuse and faults and bcheck_test.sh for CLI.
- [x] 0051k7c: Exercise HI-IDX-006 under contention. See check_stack
      and check_page_boundary in isam_mt_test.c for short transfers,
      failed reads, page promotion, reuse, paired checks and reopen.
- [x] 0051k7d: Compare call counts and latch times with 0051k6.
      See Allocator measurements in MANIFEST.md for workloads,
      sync controls, results and limitations.
- [x] 0051k8a: Build examples/hello.c with make hello. Test CRUD,
      ENOENT after delete, bcheck and exclusive creation in make check.
- [x] 0051k8a2: Adopt HI-API-001. See check_handles in isam_wrap_test.c
      and the public example. Run make fullcheck and the benchmark.
- [x] 0051k8a3: Adopt HI-API-002 for fixed records and cursors.
      See isam_handles_test.c and check_record_get() in isam_test.c.
- [x] 0051k8a4: Reopen hello, use die() and close explicitly on success.
      Test repeated runs, existing rows, incomplete pairs and schema size
      in examples/hello_test.sh.
- [x] 0051k8a5: Replace public create with isam_file_build (HI-API-003).
      Verify immediate use in hello and MT workloads, late close errors
      in isam_test.c and failed attachment cleanup in isam_wrap_test.c.
- [x] 0051k8a6: Store a generated application ID in each greeting.
      Check stable IDs on update, increasing IDs across reopen and
      physical slot reuse in examples/hello_test.sh (HI-UNIQUE-001).
- [x] 0051m1: Build from a constant table spec (HI-API-004). See
      check_table_spec in isam_test.c for sparse IDs and paired checks,
      check_handles in isam_wrap_test.c for allocation failures and
      examples/hello.c for a reusable unindexed definition.
- [ ] Once indexed CRUD works, make greeting.id a unique primary key
      and demonstrate lookup by application ID.
- [ ] 0051k8b (deferred): Add a representative Beep schema in examples/beep/.
      Use only the public isam.h API and standard C/POSIX facilities.
      Keep libisam independent of Beep and Berkeley DB. Add users.c
      and comments.c as indexed operations become available. Grow
      the Beep example with
      seeded data, CRUD, transactions and benchmarks over time.
- [ ] 0051k9: Evaluate block reservation of unique application IDs
      per logical file, shared across worker handles. Persist the
      high watermark before issuing IDs. Allow gaps after restart.
      Test concurrent allocation, isam_set_unique, exhaustion, failed
      sync, crash and reopen without duplicates. Compare against
      0051k6 using the same durability guarantees.
- [ ] 0051n: Qualify worker access with fault injection, seeded
      stress, TSan and Helgrind. Include the optional eight-instance
      test in HI-ENV-003. Keep routine checks fast.
- [x] 0052a: Insert into unique indexes under the pair write lock.
      See check_unique_insert and check_vote_insert in isam_test.c
      for collisions, splits, incomplete writes and paired checks.
- [x] 0052b: Find a row by a complete unique key (HI-API-005).
      See check_unique_insert and check_vote_insert in isam_test.c
      for splits, composite keys, read-only reopen and stale hits.
- [x] 0052c: Extract isstart and isread behavior and propose indexed
      cursor semantics and acceptance cases. No runtime changes.
- [x] 0052c1: Compare isam.h with C-ISAM 7.2. See API-REVIEW.md.
- [x] 0052c2: Combine physical movement and read (HI-API-006).
      See check_cursor_matrix, check_pending and isam_mt_test.c.
      Profiled multi-table scans check one latch per row plus EOF.
- [x] 0052c2a: Separate public flag families (HI-API-007). Check
      valid combinations and wrong enum arguments in isam_flags_test.sh.
- [x] 0052c3: Castle Bravo. Compare four racing physical cursors
      with a slot model across deletion, reuse, updates and reopen.
- [x] 0052c4: Race public indexed inserts and exact lookups across
      splits. Verify both unique indexes and reopen.
- [x] 0052h: Race secondary moves, deletion and slot reuse against
      four scans. Check exact rows between phases and after reopen.
- [x] Measure full scan costs before prefix searches. See 0052e in DESIGN.md.
- [x] 0052d: Bidirectional unique index cursors and full-key
      start and read. See check_unique_insert and check_comment_cursor.
- [x] 0052d1: Race six indexed cursor readers against two writers.
      Verify ordered and shuffled inserts and all four reopened walks.
- [x] 0052e: Partial key positioning on unique indexes. See
      check_prefix_runs, check_comment_cursor and check_unique_insert.
- [ ] 0052: Duplicate traversal. Test duplicate
      runs and page reuse.
      Test serialized behavior first, then exercise worker handles.
  - [x] 0051k8a2: Public cursor open allocates and close consumes.
  - [x] Test early close during indexed traversal.
- [ ] Extend HI-IDX-005 to public indexed mutations before release.
- [x] 0052f: Delete by primary key with isam_record_delete_key.
      See check_key_delete, check_deleted_anchor and check_stale_delete.
      Test contraction and reuse in check_prefix_runs.
- [x] 0052g: Update unique indexes by primary or verified slot.
      See check_key_update, check_unique_insert, check_vote_insert
      and check_stale_delete for movement, conflicts and slot reuse.
- [ ] 0052: Complete duplicate index maintenance (HI-IDX-004).
      Integrate CRUD and cross-check data, keys and allocation
      in bcheck. Follow 0029a for deletion. Preserve original keys
      and undo information before deletion. Remove only the matching
      duplicate ID. Carry rollback cases into transaction testing.
- [ ] 0053: Test users and comments together before adding WAL.
      Use a unique composite (user_id, id) for comment pagination.

For each step list valid transitions, observable failures and a
reproducible test for each. Inject faults at each relevant I/O
boundary. Distinguish detection today from future rollback guarantees.

From 0045 onward, use repeatable seeds and log failing operations.
Compare every supported operation against the model in batches,
including reopen, slot reuse, index mutations and later updates.
Check the complete ordered sequence of keys and IDs, failed lookups
and counts. Avoid sharing the tree's comparison implementation.

After 0053, review the B+ tree under concurrent CRUD. Try
alternatives on separate Git branches only when needed. Reuse the
same model, workload, seeds, fault cases and durability assumptions.

### Standalone utilities (0040a backlog)

Highlander CLI proposals. C-ISAM 7.2 describes the library calls
on 2-8 to 2-13 and the add_indx.c example on 7-6/7. Review the
contracts before implementation. Keep index logic in libisam.

- [ ] Provide an explicit offline rebuild of .idx from a consistent
      .dat and its index definitions. Preserve physical record IDs and
      application ID state. Recreate free-slot metadata. Verify the
      replacement with bcheck and compare ordered scans before use.
- [ ] Report per-index page utilization in read-only bcheck. Separate
      leaves from internal nodes. Show occupied and available entry
      slots and estimate space recoverable by a compact rebuild.
      Test empty, sparse and full trees against known page counts.
- [ ] isam_addindex: Build a secondary index on an existing file.
      Describe uniqueness and ordered parts, including offset, length,
      type, direction and applicable byte order or collation. Test
      populated files with holes and rejection of duplicate keys
      without publishing a partial unique index.
- [ ] isam_delindex: Drop a secondary index by ID. Reject physical
      order and the primary index. Verify after reopen that data and
      other indexes are unchanged and released pages are reusable.
- [ ] isam_indexinfo: List index IDs, roles, flags and complete part
      definitions read-only. Test files with no indexes, gaps in IDs
      and mixed directions. Verify output against the reopened schema.
- [ ] Evaluate text import and export. Index definitions describe only
      selected bytes. Decide how to map complete records, including
      unindexed fields, binary bytes and variable tails. Test round
      trips with embedded zeros, delimiters and newlines. Specify how
      to report malformed input and duplicate keys before coding.

### Remaining work, order open

- [ ] Add optional offline bcheck --scrub with exclusive access.
      Validate the pair first. Zero only deleted .dat payloads, preserving
      live records, slot states and .idx. Test interruption and retry.
      Keep ordinary bcheck read-only. This cannot erase copies in logs,
      backups or storage media.

- [ ] HI-ERASE-001: Verify zeroed index slack and retired pages in
      mutation, reuse and bcheck tests. Review WAL and backup retention.

- [x] Adopt persistent per-file unique IDs (C-ISAM isuniqueid),
      separate from reusable slot IDs.
- [x] 0042r2: Implement HI-UNIQUE-001 in DAT-HEADER-2. Check
      check_unique_ids(), check_dat_header() and bcheck_test.sh.
- [ ] ISAM-05: Extend 0051l ID tests to WAL redo, rollback without
      rewind and restore of older backups.
- [x] Extract variable-length design (1-5 to 1-6, D-2, D-3, D-5, D-7)
      before selecting physical layout and free-space policy. Include
      slot tables, valid/allocated lengths and continuation pointers.
      See CIS72-DAT-VAR and CIS72-REMAINDER for remaining unknowns.
- [ ] Implement variable-length records only after approval of the
      design and HI-VAR-001 through HI-VAR-007. Keep data independent
      of rebuilding the derived indexes.
- [ ] Establish basic reader/writer synchronization and recovery; see
      ISAM-05. Sequence atomic index maintenance with transactions.

- [ ] Add memory, transactional and other test backends as needed.
- [ ] Select CRC16 parameters and independent vectors before the
      .var codec. Run HI-VAR-006 and HI-VAR-007 with the allocator.
- [ ] Test variable-length growth, shrinkage and reuse across reopen.
- [ ] Force splits, empty-page removal and root changes at low capacity.
      Compare lookups and scans with a sorted reference after each
      change. Test duplicate rejection in a secondary index.
- [ ] Build the checker alongside the tree. Verify page ownership,
      free lists, record references and index contents both ways.
      Inject damage. Confirm check mode leaves every file unchanged.
- [ ] Remove the index on a test copy.
      Rebuild and compare all records, variable bytes and ordered
      scans with the original. Include duplicate secondary keys.

## ISAM-05  Qualify transactions and operations

- [ ] Implement transaction lifecycle and dynamic file locks (0051h).
      Test HI-CON-001/002/007 first, including promotion, no-wait
      conflicts, rollback, disjoint writers and mixed reads. Keep
      isam_tx_record_get protected. Add isam_tx_record_get_dirty.
      Define transaction binding, lifetime and separate dirty calls
      for cursors before enabling concurrent traversal.
- [ ] Specify one WAL per environment and private worker buffers.
      Log full old and new record images (absence for the missing
      side of insert/delete). Force undo before overwrite. Test
      commit order, replication,
      selective rebuild and interrupted recovery. Compare immediate
      and deferred writes before fixing the protocol (0051k5).
- [ ] Drain writers for checkpoint A. Test admission under load,
      failure before publication, restart and old log retention.
      Measure sync latency and stalled writers with identical loads.
- [x] 0051m: Stop access to an active pair after a failed mutation
      that attempted a write. Test waiting handles and pending opens
      in isam_mt_test.c and write and sync failures in isam_test.c.
- [ ] 0051m2 (release gate, HI-IDX-005 and HI-ENV-002): Replace the
      temporary flag with failure handling aware of rollback and WAL.
      Inject partial updates. Restore the old image on rollback and
      redo committed changes from the new image during recovery.
      Verify slot state, allocation and all indexes before resuming.
      Fail halfway through undo and ensure the pair stays unavailable.
      Distinguish rejected writes, successful undo, failed undo and
      uncertain sync. Contain corruption detected by concurrent readers.
      Retain the first cause and failed identity after last close until
      environment destruction. Test aliases and reopen at zero references.
      Require verification or recovery before a new owner resumes service.
      Repeat with indexed CRUD and .var.

- [ ] Inject failures at log, sync, publish and checkpoint boundaries.
      Reopen and recover twice. Verify atomicity across files and
      survival of acknowledged commits. Exercise rollback and reuse.
- [ ] Test application-managed cascading deletes across files in one
      transaction, preserving keys until all dependent deletes are
      identified. Inject failures and verify rollback/recovery of the
      entire cascade, including every affected index (DESIGN.md 0029a).
- [ ] Test HI-CON-003 with independent worker threads. Test HI-CON-004
      with competing openers and owner restart. Time full index rebuild
      separately from recovery of authoritative data.
- [ ] Run HI-CON-005 during multi-file commits. Restore a snapshot,
      compare records and indexes and test maintenance exclusion.
- [ ] Later, test replication restart at a known commit.
- [ ] Test HI-CON-006 across handles. Keep authorization outside ISAM.
- [ ] Run debug, release and sanitizer tests. Measure throughput and
      commit latency under documented durability settings.

## ISAM-06  Integrate with Beep

- [ ] Use Beep schema fixtures, then bdb_client against beepdbd.
      Verify vote counters against committed votes under contention.
      Keep the schema and migration code in Beep. Test
      schema mismatches even when record sizes match. Keep the old
      environment read-only until the new copy passes verification.

- [ ] Exercise parallel `user_add()` and `user_get()` through the
      existing service API. Plan migration and rollback separately.
- [ ] Gate Beep startup on ownership, recovery when available,
      table checks and schema validation (HI-ENV-003).
- [ ] Test `meta_process` startup failure, checkpoint failure and
      SIGTERM. Drain workers before closing the database.
- [ ] Track full-text indexing and external media files in the
      application layer. Store references in ISAM and define
      commit, rollback, backup and recovery consistency at Beep level.
      Content addressing, deduplication and perceptual hashing stay
      outside ISAM.

[manual]: https://publib.boulder.ibm.com/epubs/pdf/7897b.pdf
[formats]: https://publib.boulder.ibm.com/epubs/pdf/7897b.pdf#page=325
