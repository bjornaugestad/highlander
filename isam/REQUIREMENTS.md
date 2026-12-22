# ISAM requirements

Functional reference: C-ISAM Programmer's Manual, version 7.2,
October 2001, part number 000-7897B. Source rules are paraphrased.
Decisions are incremental; pending entries require review before
implementation. Accepted manual-derived rules may be adopted,
adapted, deferred or omitted. Highlander requirements identify
their own origin rather than attributing them to C-ISAM.

## Fixed-slot reuse — extraction for task 0030

### CIS72-ALLOC-001

Source: 1-21 to 1-22 (record-number access).
Rule: Record numbers identify positions in the data file, beginning
at 1, rather than guaranteeing permanent application identity.
Given: A fixed-length file containing distinct records.
When: Access them by their record numbers.
Expect: Each number selects the corresponding data slot.
Decision: adopt (already established in DESIGN.md).
Test: Existing record-get coverage; extend for slot reuse.

### CIS72-ALLOC-002

Source: 1-37 (data-file structure).
Rule: Deleted slots can be reused for subsequent records.
Given: A fixed-length file with a deleted slot.
When: Insert a new record.
Expect: The allocator can reuse previously deleted storage, retaining
the existing record-number-to-slot mapping.
Decision: adopt (disk-backed reuse approved; list ordering open).
Test: insert after delete; verify payload, ID and file geometry.

### CIS72-ALLOC-003

Source: 2-22 to 2-24 (index allocation), D-2 dictionary.
Rule: Available index blocks are tracked in a chained free list;
they are consumed before extending the index file. A separate
dictionary reference identifies the available data-record list.
Given: An allocation domain for index nodes with a reclaimable block.
When: Allocate a new node.
Expect: Reuse available index storage before extending the file.
Decision: adopt (0030c, IDX-FREE-1).
Test: Free a node, allocate again, verify no growth or double ownership.
Note: The cited index-block policy does not establish data-record
list ordering or mandate the same on-disk representation in ISAM.

### CIS72-ALLOC-004

Source: Appendix A, A-5 to A-7 (bcheck examples).
Rule: Check data-record and index-node free lists for consistency.
The original utility can offer to recreate a damaged data free list.
Given: A file with inconsistent allocation metadata.
When: Run the consistency checker in read-only mode.
Expect: Report the inconsistency without changing the file.
Decision: adapt (checker remains read-only; repair is separate).
0030f: bcheck takes a base name. Verify record membership against
slot state, detect repeated IDs, cycles and unreferenced pages, and
validate free-page markers. Report the first error and its location
when known. Keep the standalone physical data-file check available.
Test: Corrupt allocation metadata, check the diagnostic and unchanged
bytes. If free-space metadata is only an in-memory hint, validate
its behavior through allocator tests instead.

### CIS72-ALLOC-005

Source: 8-64 (isuniqueid), 6-5.
Rule: The unique-number counter is distinct from record numbers;
each call advances it. Rollback does not reverse this counter.
Given: A file with a unique-ID generator and a reusable record slot.
When: Reuse the slot and request a unique ID.
Expect: The unique-ID counter is independent of physical slot reuse.
Decision: pending (separate future feature; not part of task 0030).
Test: Delete and reuse a slot, then confirm the unique counter
advances even across rollback and reopen.

### HI-ALLOC-001

Source: DESIGN.md, DAT-SLOT-1 and 0029/0029b decisions.
Rule: State 0 identifies a deleted slot whose payload is zero; state
1 identifies a live record. All other states are invalid.
Given: A valid data file with deleted and live slots.
When: Allocate a slot for insert.
Expect: Never overwrite an existing live record; preserve the
zero-payload invariant for deleted slots after successful operations.
Decision: adopt (existing contract; reuse implementation pending).
Test: Mixed state, exact bytes, nonzero deleted payload, invalid
slot state, reopen, injected I/O errors and retry.

### HI-ALLOC-002

Source: 0029 and 0029b decisions; MANIFEST.md.
Rule: Physical record IDs may be reused. Application identity and
record ID are distinct. Any future allocation metadata must agree
with record state; checker and recovery must account for both.
Given: A previously deleted slot is reused.
When: Retrieve by the reused ID.
Expect: Return the new record. Existing unrelated records remain
intact. A stale physical ID is not an application identity.
Decision: adopt (physical slot identity; not an application key).
Test: Delete, reuse, retrieve, reopen and verify unchanged neighbors.

### HI-ALLOC-003

Source: Maintainer decision following 0029c review; DESIGN.md.
Rule: Store the persistent data-record free list in the .idx
metadata file, independently of user-defined indexes. Keep record
state and allocation metadata consistent; retain the existing
fixed-length .dat layout.
Given: An indexed or zero-index file with deleted records.
When: Close, reopen and insert.
Expect: Reuse remains available across reopen with bounded working
memory. Allocation may not select a live slot or return the same
slot twice without an intervening delete.
Decision: adopt (storage architecture approved; exact format,
ordering, naming, lifecycle and recovery protocol still open).
Test: Reopen and reuse, bounded-memory allocation, mixed delete/insert
traffic, all-free/all-live files, invalid or duplicate references,
short and failed I/O and checker consistency.

### HI-IDX-001

Source: Maintainer approval of 4096-byte pages and dictionary design;
DESIGN.md, IDX-DICT-1.
Rule: Encode/decode the version 1 dictionary independently of disk
I/O, with explicit little-endian fields and reserved bytes zero.
Given: A valid dictionary with two independent list heads.
When: Encode and decode it.
Expect: Exactly 4096 encoded bytes and identical logical values.
Given: A short or invalid dictionary, an unsupported version, or
unrepresentable length or page extent.
When: Decode it.
Expect: Report the specified error and leave output unchanged.
Decision: adopt.
Test: check_idx_header() and check_bad_idx_header().
Lifecycle acceptance (0030b): check_idx_lifecycle() verifies that
exclusive creation persists the dictionary and that opening checks
page geometry and list-head bounds, with no change to the format.
This covers part of the approved HI-ALLOC-003 architecture; pairing
and recovery remain open.

### HI-IDX-002

Source: CIS72-ALLOC-003 and Highlander IDX-FREE-1.
Rule: Reuse free index pages before extending the file. Reclaim
the list blocks themselves. Keep working memory bounded.
Given: 512 allocated pages released in order, then close and reopen.
When: Allocate 512 pages and then one more.
Expect: Reuse IDs 512 through 1 once each, all zero, with no file
growth. Only the last request appends. Reject invalid references,
invalid selected markers and repeated release. Preserve the output
on errors. Test short and failed transfers.
Decision: adopt the chained block policy with Highlander encoding.
Test: check_idx_pages().

### HI-IDX-003

Source: CIS72-ALLOC-002 and HI-ALLOC-003, IDX-RECORD-1.
Rule: Persist reusable record numbers in a separate stack in .idx.
Given: A serialized stream of newly deleted record IDs and pops.
Expect: LIFO across reopen, zero on empty, no change to the output
on error. Reclaim and reuse emptied pages before growing the file.
Reject malformed local metadata before mutation.
Test: isam_stack_test.c, including independent bytes, multi-page
reopen, deterministic model comparisons and injected I/O failures.

### HI-ALLOC-004

Source: C-ISAM 7.2 pp. 1-14/15, 1-37, 8-45 and maintainer review.
Decision: adopt paired base names, unchanged v1 headers and LIFO.
Given: A serialized fixed-length file with both components.
When: Delete a live record, reopen and insert.
Expect: Reuse that slot without growth or changes to other records.
Missing components, length mismatch and invalid candidate slots
must fail without automatic repair or overwriting a live record.
Test: check_pair_reuse(), check_record_delete(), check_persistence().

## Coverage

This is the initial allocation-related extraction only. Other
functions, variable-length allocation, comparison, indexing, locking,
transactions and operational facilities remain to be extracted
under ISAM-01 and ISAM-02. This document does not approve an exact
allocator representation or a new disk format.
