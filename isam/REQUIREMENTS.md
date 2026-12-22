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
Decision: adopt (0030d and 0030e use LIFO by local choice).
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
Decision: adopt (0029, 0030e and 0030f).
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
Decision: adopt (0030a through 0030f). Recovery is still open.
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
Pairing by base name was added in 0030e. Shared identity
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

## Physical access and positioning (0031 review)

These are source observations and proposed tests. No new cursor
API, globals, locking behavior or error mapping is approved here.

### CIS72-CUR-001

Source: 1-22, 8-47 (isread), 8-66 (iswrcurr), 8-68/69 (iswrite).
Rule: iswrite reports the new record number. Its own description
preserves the current record. iswrcurr makes the new record current.
Conflict: 8-47 says a current or next read after iswrite returns
the inserted record. This conflicts with the straightforward
reading of 1-22 and 8-68/69. Keep the observations separate.
Given: A is current, C follows A, and B will be appended after C.
When: Insert B and try current and next in independent runs.
Expect: Record the returned ID and both read results separately.
The reference does not unambiguously settle the read results.
Decision: pending.
Test: Compare both write variants. Avoid a fixture where B would
already be the next record after A.

### CIS72-CUR-002

Source: 1-31, 2-11, 8-17 (isbuild), 8-47 and 8-62 (isstart).
Rule: Physical record order requires no primary key. It remains
available even when indexes exist. A zero-part key descriptor
selects this order.
Given: Live IDs 2 and 4 with ID 1 deleted.
When: Select physical order at the beginning and read current.
Expect: Retrieve ID 2. No index definition is required.
Decision: adopt zero-index creation. Physical cursor API pending.
Test: Repeat with an index whose key order differs once supported.

### CIS72-CUR-003

Source: 8-47 and 8-61 to 8-63.
Rule: isstart positions without fetching the payload. After a
successful start, either current or next can fetch the start record.
Given: Select a starting record with a distinct successor.
When: Request current in one run and next in a fresh run.
Expect: Both initial reads return the selected record.
Decision: pending. Decide whether our first() already positions
on a readable record before defining next().
Test: Verify the first record is neither skipped nor repeated.

### CIS72-CUR-004

Source: 1-28/29, 8-46 and 8-48.
Rule: Moving past an end reports EENDFILE. Page 8-48 describes
the position as undefined and a further next as ENOCURR.
Given: A single live record.
When: Read first, advance past the end and advance again.
Expect: Distinguish exhaustion from absence of a current record
in the reference. Test repositioning independently.
Decision: pending. Highlander errno and post-EOF state are open.
Test: Include the reverse boundary, empty and all-deleted files.

### CIS72-CUR-005

Source: 8-47, 8-62.
Rule: A failed isstart search still selects the requested index.
A successful isread updates current record and record number.
Given: Two indexes with different traversal order.
When: Select the second with a missing exact key, then read first.
Expect: First follows the second index.
Decision: pending for indexed access. Our draft cursor takes
an index at open, with no operation to switch it.
Test: Separate index selection, search outcome and current position.

## Coverage at 0031

| Reference | Implemented evidence | Remaining scope |
| --- | --- | --- |
| 1-14/15, 8-17, 8-45 | check_pair_reuse(), check_file_lifecycle() | Indexed and variable-length creation |
| 1-22, 1-31, 1-37 | check_record_get(), check_record_delete(), check_persistence() | Physical scans and cursor position |
| 2-11, 2-22 to 2-24, D-2/D-6 | check_idx_pages(), isam_stack_test.c | B+ nodes, keys and ordering |
| A-5 to A-7 | check_page_cycle(), check_pair_io(), bcheck_test.sh | Repair and checks for future page kinds |
| 8-46 to 8-48, 8-61 to 8-63, 8-66 to 8-69 | Cursor stubs only | CIS72-CUR-001 through 005 |

This is a partial inventory. Continue ISAM-01 and ISAM-02 by
feature. Variable-length storage, locking, transactions, recovery,
backup and administrative calls still need dedicated reviews.

## CIS72-ID-001: Index numbering (0032, ISAM-03)

Source: C-ISAM 7.2, Primary Keys (1-13), isstart (2-11) and
isindexinfo (2-12 to 2-13, Figure 2-8).
Rule: A zero-part descriptor selects record order. Index number 0
queries file information. Primary index number 1 has a distinct role
from uniqueness. Other index numbers may change after index changes.
Decision: Reserve selector 0 for physical traversal in Highlander.
Reserve ID 1 even without a primary. Keep definitions stable within
a schema. See DESIGN.md for the API differences.
Given: A schema without a primary.
When: Add 63 secondary definitions, then a primary, then retry both.
Expect: IDs 2..64, then 1. ENOSPC leaves the secondary output intact.
EEXIST preserves the primary and its parts. Adding the primary first
also leaves 2 as the first secondary ID.
Test: check_schema_indexes() and check_file_lifecycle().

## ISAM-03: Physical cursors (0033)

Source: CIS72-CUR-001 through 005 above, isclose (8-20),
isdelcurr (8-25), isopen (8-44/45), isrewcurr (8-53).
C-ISAM makes the current record undefined after isdelcurr and
retains its number after isrewcurr. The descriptor selects an
access order. isclose releases locks outside transactions.
The cited calls do not specify independent Highlander cursors.

Decision: Adopt physical access (002). Resolve 001 and 003 by
keeping positioning separate from reads and ordinary writes.
Adopt the distinction in 004 between exhaustion and no current
record. Defer indexed search (005). See DESIGN.md for differences.

Given: Two cursors on one open file with live slots 2 and 4.
When: Walk in opposite orders, fail a move, retry a short buffer,
delete and reuse a current slot, then reopen the file.
Expect: Independent positions, ENOENT at either end, ENODATA
without a position, preserved positions on transfer errors and
the new bytes on reuse. File close reports EBUSY until both close.
Test: check_physical_cursors() in isam_test.c.
