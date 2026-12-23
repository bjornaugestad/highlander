# ISAM-03 coverage review (0050e)

Snapshot of 0050d, commit 7bc42f27e9e0. Run `make coverage` from
isam/ and inspect .build/gcc/coverage/*.gcov. The counts below use
GCC/gcov 14.2, -O0 and NDEBUG on 64-bit Linux. Line references are
to that commit. Recheck them after edits. Do not use these numbers
as pass thresholds.

| Source | Missed lines | Untaken branches |
| --- | ---: | ---: |
| bcheck.c | 0 | 0 |
| isam_bitset.c | 3 | 2 |
| isam_check.c | 5 | 4 |
| isam_cursor.c | 2 | 3 |
| isam_dat.c | 8 | 10 |
| isam_env.c | 2 | 2 |
| isam_file.c | 7 | 10 |
| isam_idx.c | 2 | 6 |
| isam_io.c | 0 | 0 |
| isam_io_posix.c | 9 | 8 |
| isam_key.c | 3 | 2 |
| isam_node.c | 20 | 33 |
| isam_page.c | 9 | 26 |
| isam_record.c | 5 | 6 |
| isam_schema.c | 5 | 5 |
| isam_tx.c | 14 | 0 |
| Total | 94 | 117 |

The tests executed 1709/1803 lines, called 155/162 functions and
took 1122/1239 branch outcomes. All seven uncalled functions are
transaction stubs. A single error return can serve several checks.
Inspect the branch counts even where the line ran. GCC can attach
a short-circuit outcome to an adjacent line.

Header copies are outside the totals. For example, isam_codec.h
line 44 ran in four copies of isam_all_zero and missed in one.
Check the nonzero marker tail in isam_page.c before concluding
that all callers handle nonzero input.

## Test priorities for 0050f

1. Check list corruption and page ownership before 0051 starts
   releasing tree pages. Use disposable images. Change one field
   at a time and verify the first diagnostic and unchanged bytes
   on read-only checks.
2. Check tree and dictionary boundaries. Verify the error, output
   arguments and absence of writes on rejection before mutation.
3. Exercise record reuse, cursor truncation, ID reads and close
   failures through the existing I/O backend. Check the original
   errno and the state of the handle after failure.

0050f3 exercises pre-pop failures, whole-slot truncation, ID header
errors, POSIX access modes and close error precedence in isam_test.c.
See check_reuse_reads(), check_physical_cursors(), check_unique_ids(),
check_posix_lifecycle(), check_file_lifecycle() and check_pair_io().

The notes below distinguish corruption
and I/O failures from guards that depend on a prior validation,
the target ABI or the stable-tree contract. Keep those guards.
Do not manufacture invalid arguments or introduce allocation hooks
just to reach a percentage.

## Component notes

### bcheck.c and isam_io.c

No missed lines or branches. The command-line and I/O wrapper
counts say nothing about untested failures inside their callees.

### isam_bitset.c

- 20-21. Allocation failure. Defer deterministic memory exhaustion.
- 14-16. Even UINT64_MAX bits take at most 2^61 bytes on this
  target. Adding the object header still fits size_t.

### isam_check.c

- 203-205. Fail .dat close alone after a successful check and
  .idx close. Expect the .dat diagnostic and the backend errno.
- 164-165 and 118-119. Path and record bitset allocation failures.
- 23-24. Metadata validation already checked the slot width.

### isam_cursor.c

- 112. A slot within the validated count fits the measured file.
- 102-103. Truncate a disposable file by a whole slot after
  positioning on the last record. Continuing the scan should fail
  with EIO. A partial slot fails earlier.
- 40-41. SIZE_MAX simultaneous live cursors exceed address space.

### isam_dat.c

- 331-332 and 282-283. Fail the header read in isam_set_unique.
  Also substitute a valid header of a different record length
  after open. Neither case should update the counter.
- 227-228. Schema allocation failure.
- 171-172. File creation rejects an empty index definition before
  writing. The private definition writer can reject it directly.
- 139-141 and 45-46. A nonnegative off_t quotient and a size_t
  record length both fit uint64_t here.
- 131-132 and 112-115. Test the geometry helpers directly with
  positive inputs that overflow stride, product or prefix addition
  separately. No large file is needed.

### isam_env.c

- 49-50 and 18-19. Path duplication and object allocation failures.

### isam_file.c

- 237-238. Fail only the second close. Check that both descriptors
  were consumed and that the object can be opened again.
- 160-161, 144-145, 114, 79-80, 47-48 and 18-19. Path or object
  allocation failures, including cleanup after partial acquisition.
- 102. Fail the first write and close with different errors.
  Preserve the write error and check cleanup.
- 75-76 and 65. Try fixed lengths SSIZE_MAX and zero. Expect
  EOVERFLOW and ENOTSUP respectively before creating either file.

### isam_idx.c

- 209-210. The nonnegative page count fits uint64_t.
- 205. An exact dictionary read already needs a full page. A
  smaller size afterwards requires a changed or inconsistent view.
- 79-80 and 31. Exercise the encoder with an overflowing free-page
  head and conflicting roots. Use INT64_MAX / 4096 as a page ID
  to make its start fit off_t but its exclusive end overflow.
- 75-76. A size_t length fits uint64_t on this target.

### isam_io_posix.c

- 146-147, 131-135, 57-58 and 36-38. Real fsync, fstat and close
  failures require suitable OS conditions. A regular file has a
  nonnegative size. Do not reuse a consumed descriptor. Injected
  backend errors exercise callers without entering these wrappers.
- 114-115, 91-92 and 69-70. Use a read-only file for pwrite, a
  write-only fixture for pread and an absent path for unlink.
  Check the original errno and release each descriptor once.

### isam_key.c

- 151-161 and 136-137. Both abort paths require an invalid integer
  width. Schema validation restricts widths to 1, 2, 4 and 8.
  Test rejection at the schema boundary.

### isam_node.c

0050f2 checks 241-byte keys, mismatched record lengths and a
promoted median equal to the parent separator. See insert_failures()
in isam_tree_test.c and failures() in isam_split_test.c. The same
patch covers slot arithmetic, dictionary encoding and root publication
in isam_test.c.

- 896-897. Supply a valid dictionary and a schema with a different
  fixed record length. Expect EIO before the first allocation.
- 868, 826-828 and 795-797. The root and split encoders receive
  full buffers and nodes constructed to fit the validated layout.
  Inject write errors separately from encoding failures.
- 846-847. Existing page IDs passed the read offset check. New
  ones came from the geometry-checked allocator.
- 818-819, 781-784 and 555-556. The descent already checked the
  leaf, position, fullness and duplicate status. Repeated reads
  assume stable pages. A changed count, level or path between
  reads needs an inconsistent image or workspace. The root has
  no expected level on the initial read.
- 792. Check propagation into a parent with room using a damaged
  separator. The old child must pass local order checks first.
  A promotion outside the neighboring bounds must fail with EIO.
- 778-779 and 703-704. Decoding already accepted this layout.
- 681-682, 392-393 and 348. Exercise the 241-byte limit directly
  at insert start and on a new leaf. The outer insertion
  function rejects the key before reaching either check.
  A checked internal node already has a supported layout.
- 476. An empty root is handled by callers and structural decode
  rejects zero child IDs before descent.
- 712-713, 655, 622-623, 513, 451-452, 423-424, 397-398,
  317-318, 309-310, 236-237, 203, 174 and 154-155. These paths
  propagate comparison errors. entry_compare supplies the same
  positive definition length for both operands. The current
  isam_key_compare can fail only for zero or mismatched lengths.
  Revisit if comparison becomes fallible for valid keys.

### isam_page.c

0050f1 exercises the list and ownership cases below in
check_page_cycle() and check_damage(). See CIS72-ALLOC-003 and
CIS72-ALLOC-004. Keep the original counts above for comparison.

- 537-538. Page bitset allocation failure.
- 484-485 and 447-448. Duplicate a free page after its first
  valid marker. For repeated record-list pages use a cycle below
  the head with full non-head pages and distinct record IDs.
  A self-link or return to the head fails earlier.
- 338-340. Allocation preserves the record head and returns an
  in-range page distinct from both current heads in a stable,
  consistent file. These checks defend the metadata reread.
- 272 and 269. Link the record list to the free-page head. Test
  counts above capacity and above the physical slot count
  independently, keeping the other bound valid.
- 228-229, 224-225 and 205-206. A detached page cannot also be
  a root or list head in a valid file. Corrupt the dictionary
  or a link to reference the candidate. For a matching NEXT or
  entry keep the candidate's original type so the earlier LIST
  and LISTED checks do not intercept the case.
- 124-127. Change the marker type and a padding byte separately.
- 105-108. Try zero, past EOF, self, free-page head, next page
  and record head in an active entry. Use a non-head list page
  to distinguish self from the head.
- 92-93. Point a non-head link back to the head. Also try a link
  to the record head.
- 58-59 and 40-41. Publication requires an owned, initialized
  root. Use inconsistent metadata to test rejection, for example
  a conflicting root during dictionary encoding. Do not publish
  an unowned page simply to exercise a guard.

### isam_record.c

- 115. The slot count is limited by signed file size and a stride
  of at least two. Adding one cannot overflow uint64_t.
- 107-108, 57-58 and 53-54. Fail the stack peek, state read and
  second size query independently. Check that the free ID is
  still available and the caller's output is unchanged.
- 70-71. With exclusive access the same stack entry must be
  returned by peek and pop. A mismatch needs inconsistent reads.
- 33-34. Range checking against complete slots bounds the offset.

### isam_schema.c

- 364-365, 102-103, 80-81, 39-40 and 27-28. Allocation failures
  in decoding, index creation and schema construction.

### isam_tx.c

- 5-108. Seven ENOSYS stubs account for all 14 missed lines.
  Keep them visible until transaction work supplies real handles
  and meaningful success and failure cases.
