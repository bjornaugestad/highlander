# ISAM-03 coverage review

## 0051f: deletion failures

GCC/gcov 14.2, same measurement rules as 0050g below.

| Revision | Lines hit | Functions called | Outcomes taken |
| --- | ---: | ---: | ---: |
| 0051e (290591bfddb6) | 1887/1939 | 162/169 | 1297/1357 |
| 0051f | 1892/1941 | 162/169 | 1308/1365 |

isam_tree_test.c injects 385 failures across two six-entry
deletion sequences with transfers capped at 2000 bytes. They
cover unique and duplicate indexes, a higher bound change,
root contraction, free-list updates and the last deletion.
Check the successful write prefix at interrupted reads, writes
and size queries. The count describes these fixtures only.

The previously missed release failure on a bypassed branch now
runs. A locally sorted but overlapping leaf exercises rejection
of a replacement separator. Remaining unexecuted returns in
isam_tree_remove concern a changed branch or child on reread and
failure to encode a valid shortened node. Revisit when exclusive
access changes. No coverage exclusions or score threshold.

## 0050g: results with permanent failure tests

Run `make coverage` from isam/ and inspect .build/gcc/coverage/*.gcov.
These measurements use GCC/gcov 14.2 on 64-bit Linux, -O0 and NDEBUG.
They cover the library C files and bcheck. Test programs and header
copies are outside the totals. No branches are excluded by policy.

| Revision | Lines hit | Functions called | Outcomes taken |
| --- | ---: | ---: | ---: |
| 0050d (7bc42f27e9e0) | 1709/1803 | 155/162 | 1122/1239 |
| 0050f3 (f75bdd302bfb) | 1735/1803 | 155/162 | 1170/1239 |
| 0050g | 1757/1803 | 155/162 | 1192/1239 |

0050f1 through 0050f3 added coverage of 26 lines and 48 outcomes.
All seven uncalled functions are in isam_tx.c. The marker padding
test also reached the previously missed copy of isam_all_zero in
isam_codec.h. The original component notes below refer to 0050d.

### 0050f4 review of gaps in 0050f3

| Reason | Missed lines | Untaken branches |
| --- | ---: | ---: |
| Allocation and path construction failures | 17 | 18 |
| POSIX call failures below io_ops | 5 | 4 |
| Consistency checks across reads | 5 | 12 |
| Comparison error propagation | 9 | 13 |
| Other guards and target limits | 18 | 22 |
| Transaction stubs | 14 | 0 |
| Total | 68 | 69 |

The first two rows are covered by 0050g. The next three are
a code review assessment under the current contracts. Do not turn
that assessment into a coverage adjustment or remove the checks.

1. Allocation failures include object creation, schema decoding,
   bitsets and paths. An allocation and its caller can both report
   the same failure. The six outcomes in isam_file.c include cleanup
   after one component has already been acquired.
2. In isam_io_posix.c, open-time fstat, size-query fstat, close and
   fsync can fail. Replacing an io_ops callback tests its caller
   without exercising the system call wrapper. A negative size for
   an ordinary file is counted separately under target limits.
3. Under exclusive access, repeated reads see the same tree during
   validation and split planning. See isam_node.c 555, 781-783 and
   818. Allocation must preserve the record head and return a page
   distinct from the list heads (isam_page.c 338-339). Peek and pop
   must agree (isam_record.c 70). Revisit these assumptions if the
   access model changes. A changed image between reads is a distinct
   fault model from a single damaged but stable file.
4. The 13 comparison outcomes in isam_node.c share one cause.
   Both lengths supplied by entry_compare equal the validated key
   length. The current tree comparator cannot report a length error
   on this path. Recheck if tree comparisons can fail for valid keys.
5. The remaining guards cover arithmetic bounds, impossible integer
   widths, zero child IDs, repeated layout checks and encoding of
   internally constructed nodes. Revisit on ABI or format changes.
6. Test transactions with real handles when implemented. Keep the
   seven stubs visible in the meantime.

### 0050g: allocation and POSIX failures

The 0050f4 experiment is now part of make check and make coverage.
Only isam_wrap_test links with --wrap. Each operation fails once
at the selected call. Cleanup runs normally. If a call disappears
or changes order, review the affected call counts against the code.
The fixture uses a four-byte schema with one primary key.

1. Fail calloc in environment, file and schema construction and
   in primary and secondary index creation. Fail strdup on opening
   the environment. Retry construction normally after each failure.
2. Fail the first and second asprintf separately in each of file
   creation, open and paired checking. Check for leftover files
   after failed creation. Fail malloc during definition decode on
   open. Fail each of the first three calloc calls in a paired
   check (schema, record bitset, page bitset). Expect ENOMEM.
3. Fail each fstat site and fsync with EIO. For close, consume the
   descriptor before returning EIO. Verify unchanged outputs on
   failed open and size queries and recheck the pair afterwards.

The 20 failures added 22 lines and 22 outcomes to the normal run,
leaving 46 lines and 47 outcomes unexercised. A separate debug run
under Valgrind with --track-fds=yes found no leaks or extra open
descriptors.

## 0050e: original baseline and component notes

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

## Original test priorities for 0050f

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

The notes below distinguish corruption and I/O failures from guards
that depend on prior validation, the target ABI or the stable-tree
contract. Keep those guards.
Do not manufacture invalid arguments or introduce allocation hooks
just to reach a percentage.

## Component notes at 0050d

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
