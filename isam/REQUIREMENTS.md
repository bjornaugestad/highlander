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
Decision: adopt separately from physical slot allocation (0042r2).
Test: Delete and reuse a slot, then confirm the unique counter
advances even across rollback and reopen.

### HI-ALLOC-001

Source: DESIGN.md, DAT-SLOT-1 and 0051g.
Rule: State 0 identifies a deleted slot with arbitrary payload bytes.
State 1 identifies a live record. All other states are invalid.
Given: A valid data file with deleted and live slots.
When: Allocate a slot for insert.
Expect: Never overwrite a live record. Ignore the deleted payload and
write the entire replacement before publishing state 1.
Decision: adopt (0051g supersedes the zero-payload rule from 0029).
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
DESIGN.md, IDX-DICT-2.
Rule: Encode/decode the version 2 dictionary independently of disk
I/O, with explicit little-endian fields and reserved bytes zero.
Given: A valid dictionary with two independent list heads and 64 root slots.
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
Test (0049d2): Reuse the free-list head and publish one root.
Reopen and verify both heads and all other roots. Reject roots
without definitions, missing trees, collisions and unreachable pages.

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
0051j2 adds isam_mt_test coverage through public delete and insert.
Verify exclusion during page publication and release, LIFO order
across reopen and a second fill without file growth.

### HI-IDX-004 — automatic index maintenance

Source: C-ISAM 7.2, 1-10 (Flexibility), 1-26 (isrewcurr and
isrewrec), 2-30 (index maintenance), maintainer review (0045).
Rule: Record operations maintain every applicable index automatically.
The caller defines indexes and selects access paths. It never has
to extract keys or update index entries to perform CRUD.
Given: Two files with the same record layout, one with an extra index.
When: Run identical insert, update and delete calls on both files.
Expect: After each successful call every index reflects the live
records. A defined primary must be unique and immutable. Reject a
primary change even for updates by physical slot. This differs
from isrewrec because Beep references stable application keys.
Reject a unique collision on the last index before changing anything.
Test: Repeat after reopen and slot reuse. Compare every ordered
sequence with live records and run bcheck. See HI-KEY-008.
Status: Insert supports unique indexes. Indexed update and keyed
delete also require a primary. Indexed slot delete returns ENOTSUP.

### HI-IDX-005 — stop ordinary access after possible corruption

Source: Highlander maintainer review before 0049a, HI-CON-004.
Rule: A detected corrupt tree or a failed operation that may have
left partial changes takes the entire affected ISAM file out of
service. Preserve the original error. Allow administrative checks
and recovery. Do not repair automatically on ordinary access.
Test: Inject a partial write, a later failure after a successful
mutation and a failed sync. Verify that no ordinary handle can
continue using the file. A rejected key before mutation must leave
the file usable. Recover authoritative data before rebuilding indexes.
Status: 0051m covers failures after attempted writes. Detection
before writes and recovery remain release gates.

### HI-IDX-006 — fixed stack tops (0051k7a)

Implemented in 0051k7b. Apply CIS72-ALLOC-002/003 and HI-IDX-001
through 003 with the new geometry and marker rules in IDX-DICT-3,
IDX-RECORD-2 and IDX-FREE-2. Retire the two movable heads and
adjust page-number fixtures. Keep HI-IDX-005 separate.

1. Check independent byte fixtures for an empty 12 KiB index,
   reserved bytes, root offsets, missing tops and old versions.
   Verify that stack operations preserve page zero and all roots.
2. For both stacks compare with an independent LIFO model across
   reopen at depths 0, 1, 509, 510, 511, 512, 1021, 1022 and 1023.
   Drain and refill without growth. Repeat the two-delete and
   two-insert cycle without allocating or releasing a list page.
3. Free pages 3 through 513 in order. Page 513 holds the full
   copy. Check that page 2 has count zero and next 513. Allocate
   513 first, then 512 through 3, each once and entirely zero.
   Verify unchanged markers across both moves. Reuse former list
   pages as ordinary free pages and as list pages again.
4. Reject a wrong selected slot, link, type or fill before writing.
   Check repeated release, reserved IDs and invalid successors.
   For records retain the live-slot check before overwriting data.
5. Check both chains and all trees together in bcheck. Reject
   cycles, duplicate ownership and unreachable pages. Free pages
   3 through 1024 in order, then change the empty top's link from
   1024 to 513. Expect bcheck to report lost ownership even though
   the selected successor is locally valid. Check read-only bytes.
6. Inject short transfers and failures across both page boundaries.
   Preserve errno and output IDs on failure. Compare file images
   when no write succeeded. Repeat paired worker and reopen tests
   against the new publication order. Measure profiles separately
   from correctness checks.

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
When: Walk in opposite orders, fail a move, retry a failed read,
delete and reuse a current slot, then reopen the file.
Expect: Independent positions, ENOENT at either end, ENODATA
without a position, preserved positions on transfer errors and
the new bytes on reuse. File close reports EBUSY until both close.
Test: check_physical_cursors() in isam_test.c.

## Indexing (0037, ISAM-02)

Chapter 2 of the October 2001 edition, printed pages 2-3 to 2-31.
The entries below are reference rules and proposed acceptance cases.
Existing schema or allocator tests cover only the named subset.
No indexed file operations, new limits or disk layout are approved
by this extraction. See CIS72-BTREE-NODE for D-6 layout evidence.

| Pages | Subject | Entries |
| --- | --- | --- |
| 2-3 to 2-10 | Definitions, flags and mixed directions | 001 to 004 |
| 2-8 to 2-13 | Lifecycle, physical order and discovery | 005 to 007, CIS72-ID-001 |
| 2-14 to 2-17 | Levels, routing and lookup | 008 and 009 |
| 2-18 to 2-22 | Growth, deletion and reuse | 010 to 012 |
| 2-23 to 2-25 | Allocation and capacity | 013 and 014 |
| 2-26 to 2-29 | Optional compression | 015 to 017 |
| 2-30 to 2-31 | Index maintenance, localization and summary | 018 and 019 |

Detailed type semantics (chapter 3), partial searches (isstart and
isread), localized comparisons (Appendix B), transaction recovery
and per-call errors need separate review. Tests below use small
invented fixtures except where a manual figure is identified.

### CIS72-IDX-001

Source: 2-3 to 2-6, 2-10 and 8-10 (isaddindex).
Rule: Only bytes in the fixed prefix may contribute to an index.
Given: A record with minimum length 12 and maximum 200.
When: Define a four-byte part at offset 8, then try offset 9.
Expect: Only the first range fits, even for a 200-byte record.
Decision: Already enforced for schema arguments. Disk validation
pending.
Test: Accept the boundary. For rejection use malformed metadata once a
decoder exists. Never trigger a caller assertion.

### CIS72-IDX-002

Source: 2-4 to 2-10, Figures 2-1 to 2-5.
Rule: Parts select byte ranges by zero-based start, length and type. A
range can cover only part of a field. Each index has its own ordered
description.
Given: Bytes ABCDEFGH, with parts (5,2) then (0,3), both byte keys.
When: Extract in descriptor order. Change bytes 3, 4 and 7.
Expect: Both extractions yield FGABC. Changing byte 6 changes the key.
Decision: adopt for in-memory extraction. See HI-KEY-004.
Test: Check noncontiguous ranges, reverse offsets, embedded zeros and
independent definitions on the same record.

### CIS72-IDX-003

Source: 2-7/8, 2-10 and 2-31, F-2.
Rule: Each part defaults to ascending and may independently descend.
The prose on 2-8 says IDESC but the example and header use ISDESC.
Given: A byte category ASC and integer score DESC, with (B,9), (A,2),
(A,7).
When: Read in key order and then backwards.
Expect: Forward gives (A,7), (A,2), (B,9). Reverse gives (B,9), (A,2),
(A,7).
Decision: adopt per-part direction and comparison (HI-KEY-003/006).
Indexed traversal remains pending.
Test: Verify the first differing part decides. Equal scores must
compare equal within a category. Reverse traversal must invert the
complete order.

### CIS72-IDX-004

Source: 2-6 to 2-10, 2-25, 2-31, 8-10 and F-3.
Rule: Uniqueness applies to the whole selected key. The printed header
defaults to 8 parts and 120 bytes total. F-3 notes a 16-part, 240-byte
AF251 variant.
Given: Two records with the same selected prefixes and different
unselected suffixes.
When: Insert both under each uniqueness policy.
Expect: Unique rejects the second. Duplicate-enabled permits both.
Equal first parts alone do not imply a collision.
Decision: Keep 16 parts. BTREE-1 (0044b) uses a
240-byte maximum. DEF-1 stays unchanged. See HI-KEY-008 for ties.
Test: Vary only the final selected byte. Check collisions on insert and
update, including unchanged data after rejection.

### CIS72-IDX-005

Source: 2-5, 2-8 to 2-11 and 8-10.
Rule: Creation allows at most the primary. Add a secondary under
exclusive read/write access by indexing existing records. Dropping a
secondary requires exclusive access and its descriptor. The primary
cannot be dropped.
Given: A populated file with a primary, a hole and two live records.
When: Build a secondary, traverse it and drop it. Attempt to drop the
primary.
Expect: Only the live records appear. Data and other indexes survive.
Primary removal fails.
Decision: HI-DEF-002 permits secondary definitions at creation.
Add and drop on populated files and locking remain pending.
Test: Test empty and populated files, denied access, duplicate
definitions and conflicting live keys when adding a unique index.
Review 8-10 separately for non-rollback and recovery.

### CIS72-IDX-006

Source: 2-11, 2-12/13, Figures 2-7 and 2-8.
Rule: A zero-part descriptor selects physical access even with other
indexes. File information uses number 0. Primary number 1 is reserved
for the primary, and secondary numbering can change.
Given: Records 1 and 2 whose keys sort in reverse physical order.
When: Select physical order, select key order and return to physical
order.
Expect: Physical traversal gives 1,2 and key traversal gives 2,1. No
synthetic key is needed.
Decision: See CIS72-ID-001 and 0033. Stable schema IDs are a local
choice.
Test: Repeat without a primary and after adding and dropping a
secondary.

### CIS72-IDX-007

Source: 2-12/13 (isindexinfo) and F-3.
Rule: File information reports index count with a variable-length flag,
maximum record length, node size and record count. Minimum length is
returned via isreclen. Individual queries describe each key.
Given: A variable-length file with known bounds, two indexes and three
live records.
When: Query metadata and enumerate definitions after reopen.
Expect: Separate the flag from the count and recover both lengths,
sizes, count and part definitions.
Decision: Adopt schema discovery in HI-DEF-003. Runtime counts,
node size and variable-length flags remain outside this interface.
Test: Cross-check the catalog against the definitions used to build the
file. Include a localized index after Appendix B review.

### CIS72-IDX-008

Source: 2-14 to 2-16, Figure 2-9.
Rule: Level zero holds every key with its record reference. Higher
levels point down one level. A promoted key remains represented at leaf
level.
Given: A tree with several internal levels.
When: Walk from the root and independently enumerate live records.
Expect: All leaves have equal depth. Each live record has one matching
leaf entry per index.
Decision: Check structure and slot bounds in 0049d1. Check live
record coverage and matching keys for unique inserts in 0052a.
Test: Check for dangling references, cycles, wrong levels, lost keys
and duplicate references to the same slot.

### CIS72-IDX-009

Source: 2-15 to 2-17, Figure 2-9.
Rule: An internal key bounds its child inclusively from above. A
further unkeyed pointer may cover greater values. Confirm a match at
the leaf.
Given: Upper bounds 10 and 20 with an overflow child and distinct keys.
When: Seek 10, 11, 20, 21 and a missing value inside an interval.
Expect: Equality goes to the bounded child. Larger values proceed to
the next interval. A leaf miss stays a miss.
Decision: Use exact child maxima and a mandatory final child. See
BTREE-1 in DESIGN.md for duplicate boundaries (0044b).
Test: Trace each descent. Repeat in mixed key order. Check that an
internal match alone never returns a record.

### CIS72-IDX-010

Source: 2-18/19, Figure 2-10.
Rule: For an ordinary full-node insertion, include the incoming key
when choosing the median. Split roughly in half and promote a boundary.
Splits can propagate through the root.
Given: A four-entry leaf root containing 18, 89, 143, 414.
When: Insert 44.
Expect: Leaves contain [18, 44, 89] and [143,414]. A new level routes
equality with 89 left.
Decision: Adopt leaf and internal median splits (0049a and 0049b).
Four is an illustrative capacity. 0049c propagates separators in
memory. 0049e writes the affected pages and publishes new roots
under exclusive caller control. Indexed CRUD remains disabled.
Test: Look up all five after reopen. Force a second root split and
check every level.

### CIS72-IDX-011

Source: 2-19 to 2-22, Figures 2-11 to 2-13.
Rule: When the incoming key exceeds all entries in the full node, the
illustrated strategy puts it alone in a new node.
Given: The previous fixture with 415 and 416 added to the right leaf.
When: Insert 417.
Expect: The full leaf [143, 414, 415, 416] survives. A new leaf holds 417.
Parent bounds are 89 and 416 followed by the greater branch.
Decision: Use index order including ascending ID ties (HI-KEY-008).
Only insertion past the last leaf entry selects a sequential split.
Propagate that decision up the path. A median leaf split must not
become sequential solely because a promotion lands at the end.
The manual leaves ties and internal split policy unspecified.
Test: Check the illustrated shape and all lookups. Contrast a middle
insertion and a smaller-than-all insertion. No symmetric optimization
is assumed.

### CIS72-IDX-012

Source: 2-22 (Removing Keys), 2-24.
Rule: Deleting a record removes its entry. A node emptied of keys
becomes available for reuse. The text does not prescribe a minimum
fill, sibling borrowing or a root-collapse algorithm.
Given: Two records with equal keys plus a neighboring leaf.
When: Delete one record, then empty a non-root leaf and allocate again.
Expect: The other matching record survives the first delete. No
reachable pointer leads to a freed page. Reuse precedes growth.
Decision: Remove childless nodes. Keep a single child below the root
to preserve leaf depth. See BTREE-1 for root contraction and reuse.
Test: Delete the largest key of a bounded child. Check searches on both
sides, then delete through an empty tree and reinsert.

### CIS72-IDX-013

Source: 2-23/24, Figure 2-14 and D-6.
Rule: The index file holds one dictionary plus key descriptions, tree
nodes and list nodes. Free-list blocks are chained and consumed before
extending the file.
Given: Two index roots and a free page from an earlier drop.
When: Force one node allocation and reopen.
Expect: Reuse leaves file length unchanged. Each tree keeps its own
references.
Decision: Share the checker page set across trees and lists. See
CIS72-FREE-NODE.
Test: Extend allocator checks to prove reachability and disjointness of
both trees, metadata, free pages and record-stack pages.

### CIS72-IDX-014

Source: 2-16 and 2-24/25.
Rule: With uniform capacity n keys and h levels above leaves, the
illustration bounds records by n times (n+1)^h. Shorter keys can
increase capacity and also create collisions.
Given: A model with n=4 and h=2.
When: Calculate full capacity and compare two keys differing only
outside a selected prefix.
Expect: Capacity is 100. The shortened keys compare equal.
Decision: Illustrative model only. The 75 percent example is no
occupancy guarantee.
Test: Derive actual capacity from the approved page format. Test exact
fit and one extra entry for each node kind.

### CIS72-IDX-015

Source: 2-26/27, Figure 2-15.
Rule: LCOMPRESS omits the prefix shared with the preceding key and
records the length in one byte.
Given: Consecutive byte strings CAR and CAT.
When: Encode and decode the second after the first.
Expect: Two shared bytes and suffix T reconstruct CAT.
Decision: Pending. Restart rules at page boundaries are unspecified
here.
Test: Compare decoded order with plain keys. Exercise zero overlap and
an invalid count larger than the predecessor.

### CIS72-IDX-016

Source: 2-26 and 2-28, Figure 2-16.
Rule: TCOMPRESS counts omitted trailing spaces in one byte and can
combine with prefix compression.
Given: Two fixed-width keys with a common prefix and two trailing
spaces.
When: Round-trip with each technique and both together.
Expect: Restore the original widths and spaces. Internal spaces
survive.
Decision: Pending.
Test: Exercise all-space keys, embedded zero bytes and counts that
would exceed the defined width.

### CIS72-IDX-017

Source: 2-26 and 2-29, Figure 2-17.
Rule: DCOMPRESS substitutes a two-byte indication for repeated keys.
COMPRESS combines all three techniques.
Given: Three equal keys associated with different records.
When: Traverse, remove one occurrence and reopen.
Expect: Every surviving record remains accessible. Compression cannot
change logical multiplicity.
Decision: Pending. D-6 leaves flag encoding unclear.
Test: Compare all eight combinations against plain traversal where
duplicates are allowed. Check deletion of the first copy.

### CIS72-IDX-018

Source: 2-30 (index maintenance).
Rule: More affected indexes imply more update work. The manual suggests
building an occasional index for batch processing and dropping it
afterwards.
Given: Two indexes on disjoint fields plus an unindexed payload.
When: Rewrite the payload, then one indexed field.
Expect: The first rewrite preserves both logical orders. Only the
affected order may change on the second.
Decision: Functional test proposed. Temporary index lifetime remains
open.
Test: Verify lookups before and after reopen. Treat timing examples as
workload observations, never acceptance thresholds.

### CIS72-IDX-019

Source: 2-10, 2-13 and 2-31.
Rule: Localized character fields can use a specific collation. The
manual refers to Appendix B for creation and discovery.
Given: Two strings ordered differently by byte order and a chosen test
collation.
When: Build one index per file, traverse and reopen.
Expect: Each index reproduces its own order.
Decision: See CIS72-GLS-002 through 005. Decide how to
identify a comparator on reopen.
Test: Specify equal-weight strings, uniqueness and missing collation
behavior before coding. Test that reversing traversal leaves equality
unchanged.

## Key types and collation (0038, ISAM-02)

Scope: Chapter 3 and Appendix B as they affect indexed comparison.
The reference is C-ISAM 7.2, October 2001. Printed pages below.
Examples describe acceptance cases, not executable or passed tests.
HI-KEY entries are Highlander proposals. No new disk format, supported
type, callback signature or error mapping is approved here.

| Pages | Coverage |
| --- | --- |
| 3-3 to 3-8 | TYPE-001 and 003, record layout and numeric fields |
| 3-9 to 3-12 | TYPE-002 to 004, character and numeric conversions |
| 3-13 to 3-19, F-10 | TYPE-005, packed decimal comparison only |
| B-2 to B-8 | GLS-001 and 002, locale identity and ordering |
| B-8 to B-12 | GLS-002 to 005, creation, discovery, access and checks |

Conversion function inventory, decimal arithmetic, GLS installation,
legacy migration and glfiles options (B-12 to B-16) remain outside
this pass. Figures 3-2 and 3-4 and the B-8 mapping were checked
against the rendered pages. See CIS72-IDX-001 through 004 and 019.

### CIS72-TYPE-001

Source: 3-3 to 3-8, Figures 3-1 to 3-6.
Rule: Each key part supplies its position, type and byte length.
Non-key bytes need no field declarations. Only the fixed prefix of
a variable-length record can supply key material.
Given: Two records with the same key ranges and different padding,
non-key fields and variable tails.
When: Extract the same composite key from both.
Expect: Identical parts in declaration order.
Decision: adapt. Retain the fixed-prefix constraint. Numeric parts need
no alignment assumption.
Test: Place a four-byte integer at offset one. End another part
exactly at the minimum record length. Check unchanged input bytes.

### CIS72-TYPE-002

Source: 3-4, 3-9 (ldchar and stchar), B-7/8.
Rule: CHARTYPE uses values 0 through 255 in code-set order. Fixed
character storage uses blank padding without a required terminator.
The conversion helpers bridge this convention and C strings.
Given: A four-byte character field containing AB and two spaces.
When: Convert to a C string and back using the reference convention.
Expect: The field again occupies four bytes with trailing blanks.
Decision: adapt. Keep ISAM_KEY_BYTES opaque. No implicit trimming,
padding, case conversion or C string interpretation. See HI-KEY-001.
Test: Distinguish conversion of character fields from raw extraction.

### CIS72-TYPE-003

Source: 3-4 to 3-7, 3-10/11 (ldint, stint, ldlong, stlong).
Rule: INTTYPE and LONGTYPE are signed, respectively two and four
bytes, most significant byte first in data and index files.
Given: The value 258 represented in each reference width.
When: Store using the corresponding reference conversion.
Expect: Hex 01 02 and 00 00 01 02 respectively, on either host order.
Decision: adapt. Reference only. This concerns integer fields, not every
dictionary or pointer field in Appendix D. Highlander payloads stay
opaque. Numeric interpretation for indexing needs an explicit rule.
Test: Contrast 255 and 256, then compare a negative value with zero.
Unsigned byte ordering alone cannot implement signed numeric order.

### CIS72-TYPE-004

Source: 3-4, 3-6, 3-11/12 and 3-19.
Rule: FLOATTYPE and DOUBLETYPE depend on the machine representation.
The general portability discussion on 3-7 has this exception.
Given: A file produced with a different floating-point layout.
When: Considering a numeric key over the original bytes.
Expect: No portable interpretation follows from the type name alone.
Decision: defer. Outside the current byte and integer scope.
Test: Before adoption specify representation, signed zero, NaN and
infinities. Do not default to byte ordering for numeric floats.

### CIS72-TYPE-005

Source: 3-13 and 3-19 (DECIMALTYPE), F-10 (packed storage).
Rule: The decimal index equivalence to CHARTYPE concerns a sortable
packed representation. F-10 describes unsigned byte comparison,
base-100 digits and lengths from 2 to 17 bytes.
Given: Equal-width packed encodings of negative, zero and positive
values produced by a reference converter.
When: Sort by unsigned bytes.
Expect: Numeric order. This does not apply to arbitrary decimal text.
Decision: defer. No packed codec inferred here.
Test: Require verified reference vectors before implementing it.

### CIS72-GLS-001

Source: B-2 to B-7 (locale names and CLIENT_LOCALE), B-10.
Rule: Language, territory, code set and an optional modifier select
the locale. The default when unset is en_us.8859-1. Invalid settings
may cause the reference to build an index with default settings.
Given: Dictionary and telephone-book rules for one language.
When: Select a rule and later request an unavailable rule.
Expect: The modifier can matter. Reference fallback risks creating
an unintended order.
Decision: adapt. Highlander must not silently substitute an incompatible
order. Creation failure policy remains to be specified.
Test: Distinguish an absent request from an unresolvable explicit one.

### CIS72-GLS-002

Source: 1-13/14, 2-31, B-7 to B-10, Figure B-1.
Rule: CHARTYPE uses code-set order. NCHARTYPE uses localized order.
A localized index can be created by isbuild or isaddindex. B-9
requires one collation sequence across all indexes of a file.
Given: A localized index using sequence A.
When: Request another localized index using incompatible sequence B.
Expect: The combination violates the reference requirement. B-9
does not specify the exact rejection point or errno.
Decision: pending. Keep type selection separate from locale scope. Review
one shared localized rule versus independent rules per part.
Test: Use two files for incompatible orders. Check that one file's
order cannot accidentally change the other's.

### CIS72-GLS-003

Source: B-11, 8-33 (isglsversion), 8-38 (islanginfo), D-2/3.
Rule: isglsversion reports presence (1), absence (0) or failure
(-1). Despite its name it does not return a comparator version.
islanginfo identifies the associated specification when present.
See DICT-012 and DICT-027 in CISAM-7.2-FORMAT.md.
Given: A localized file, a plain file and a nonexistent path.
When: Inspect each by name from a fresh process.
Expect: Distinct present, absent and error results. The localized
file identifies the rule. No callback address survives a restart.
Decision: adapt. Keep persistent rule identity separate from runtime
resolution. D-3's 36 bytes do not establish the string encoding.
Test: Resolve the same identity to a new function context on reopen.

### CIS72-GLS-004

Source: 1-14, 1-21, B-11 (localized lookup and modification).
Rule: Lookup using an incompatible collation fails. Programs that
modify indexed records must select the matching locale.
Given: A tree built under A and a client configured for B.
When: Seek through the localized index.
Expect: Failure. The mismatch must not look like an absent key.
Decision: pending. The cited rule does not establish failure at file open.
Highlander must choose when to resolve and reject mismatches.
Test: Exercise missing, changed and matching rules before lookup
and mutation. Verify both files remain unchanged on refusal.

### CIS72-GLS-005

Source: B-12 (bcheck), B-6/7 and B-11.
Rule: For localized indexes the reference checker requires
INFORMIXDIR and CLIENT_LOCALE and checks the selected locale.
Given: A structurally valid localized tree built under A.
When: Check under A, under B and with configuration missing.
Expect: Only a matching, configured check can certify ordering.
The default from B-7 does not override the B-12 utility requirement.
Decision: adapt. Reuse the comparison contract in Highlander's checker.
The mechanism for loading user rules in a separate process is open.
Test: Distinguish unavailable comparison from incorrect tree order.
Include an ordinary byte index requiring no locale provider.

### HI-KEY-001

Source: Highlander isam.h, isam_schema.c and DESIGN.md.
Rule: Order for equal-length byte parts is unsigned
lexicographic order over all bytes. Integer keys use the declared
signedness, width and byte order. See HI-KEY-005.
Given: Hex 41 00 7f, 41 00 80 and 41 00 ff.
When: Compare in both directions.
Expect: Ascending order as listed, even past zero. Descending
reverses the result. Equal values stay equal in both directions.
Decision: adopt for individual parts (0041a). Composite tests follow.
Test: Cover widths 1, 2, 4 and 8. Include extrema, zero, unaligned
input and differences that overflow subtraction. Compare triples
for transitivity and swap operands to verify opposite signs.

### HI-KEY-002

Source: Highlander DESIGN.md, CIS72-IDX-003/004 and 019.
Rule: Logical equality uses all declared parts before any
physical duplicate ordering. The manual sections reviewed do not
settle ties between distinct byte strings of equal collation weight.
Given: A test comparator equating A and a, followed by a numeric part.
When: Compare (A,2), (a,2) and (a,3), each at a different record ID.
Expect: The first two compare equal. The third differs. Under HI-KEY-008,
a unique index rejects the second and a duplicate index retains both.
Decision: adopted in HI-KEY-008 (0042r2).
Test: Reverse the numeric part. Check equal pairs, a duplicate run
across a leaf boundary, lookup, deletion of one ID and reopen.

### HI-KEY-003

Source: CIS72-IDX-003 and the 0039 schema milestone.
Rule: A bare key type selects ascending order. Combining the type
with ISAM_KEY_DESCENDING selects descending order for that part.
Given: A schema with two indexes over the same fields.
When: Define opposite directions for the same part and mix both
directions with all three supported base types.
Expect: Each borrowed definition reports its original base type
and a separate descending flag. Other parts remain unchanged.
Decision: adopt for in-memory definitions only.
Test: check_schema_key_directions() and check_schema_index_parts().
Verify independence, all 16 slots and preservation after ENOSPC.

### HI-KEY-004

Source: CIS72-IDX-001/002, CIS72-TYPE-001 and milestone 0040.
Rule: Concatenate selected bytes in declaration order. Count each
range independently, including overlaps. Preserve numeric bytes,
embedded zeros, padding and descending parts exactly as supplied.
Given: A complete definition and separate source and destination.
When: Extract into a buffer at least as large as the aggregate length.
Expect: Only the key prefix is written. If any selected range is
missing or capacity is insufficient, leave the entire buffer intact.
Decision: adopt for private in-memory use. Reject a size_t sum
overflow when adding a part without changing the definition.
Test: check_key_length(), check_key_extraction(), check_key_bounds().

### HI-KEY-005

Source: CIS72-TYPE-003 and Highlander 0041a.
Rule: Interpret numeric parts in native order unless explicitly
declared big or little endian. Resolve the default in the schema.
The record and extracted key retain the original bytes.
Given: Two-byte parts with hex values 00 01 and 01 00.
When: Compare as unsigned big endian, then little endian.
Expect: The first value sorts lower, then higher. Descending order
inverts each nonzero result without affecting equality.
Decision: adapt. The caller supplies the representation. Endian
modifiers are mutually exclusive and apply only to integer parts.
Test: check_key_comparison() and check_integer_order(). Include
signed limits, unaligned buffers and equal prefixes of unequal size.

### HI-KEY-006

Source: CIS72-IDX-002/003 and HI-KEY-001/003/004/005.
Rule: Compare two complete extracted keys in descriptor order.
Each part uses its own type, byte order and direction. The first
unequal part decides. Equal parts throughout yield logical equality.
Given: Bytes, a signed big-endian integer and an unsigned little-
endian integer extracted from nonconsecutive ranges.
When: Compare all pairs for each combination of directions.
Expect: The signs match the independent tuple ranks. Changing
unindexed bytes does not affect equality. Neither input changes.
Decision: adopt for private full-key comparisons. An empty definition
or either wrong length gives EINVAL and leaves the result intact.
Test: check_composite_order() and check_composite_bounds(). Include
equal prefixes through part 15 and all triples of the small model.

### HI-KEY-007

Source: CIS72-GLS-002/004, HI-KEY-001 and 0041c.
Rule: Compare two explicit text spans with a caller-supplied rule
and context. Pass both lengths unchanged, including zero. The rule
owns equality and reports errors separately from its signed result.
Given: Two strings with a common prefix, possibly containing zeros.
When: Compare in both directions, then inject a callback failure.
Expect: Normalize any successful sign before reversing direction.
Preserve equal weights. On failure preserve errno and leave the
caller's result untouched even if the callback wrote its output.
Decision: adopt for private in-memory text comparison only.
Test: check_text_comparison().

### CIS72-DUP-001

Source: C-ISAM 7.2 (October 2001), 1-21, 8-46 (isread), 8-61
(isstart), C-3 Figure C-3 and C-5 Figure C-4. See CIS72-IDX-004.
Rule: ISGTEQ selects the first entry at or above the search value.
ISGREAT selects the first strictly greater entry. ISEQUAL requires
a match. The example on 1-21 starts with the first matching record.
The cited passages do not specify a tie breaker among equal keys.
Given: Two records with the same alternate key, duplicates allowed.
When: Write the second, then read the first in that index order.
Expect: Figure C-3 describes successful status 02 for a write or
rewrite creating an allowed alternate-key duplicate and for a read
whose next record has an equal current key. Figure C-4 lists EDUPL
(100) for a prohibited duplicate, including during isaddindex.
Decision: adopt the success/error distinction. No new
status channel proposed. The two cases must be tested separately.
Test: Repeat with a unique index and with existing duplicates when
building one. Verify the last equal entry has no equal successor.

### HI-KEY-008

Source: CIS72-DUP-001, CIS72-IDX-004, HI-KEY-002/006/007.
Rule: Logical equality uses every selected part and no ID.
A unique index rejects an equal key belonging to another live ID.
A duplicate index orders ties by increasing record ID.
Given: The 0042 fixture in DESIGN.md and a unique secondary index.
When: Seek all five ways, change indexed values, delete and reuse.
Expect: See the fixture for exact positions. A rejected change leaves
the record, every index and free space unchanged. A comparison error
propagates without being interpreted as equality or absence.
Decision: adopted for full keys (0042r2).
Test: Run the 0042 cases against an independent ordered model first,
then against split leaves, reversed scans and reopened files.

### HI-ERASE-001

Source: Highlander privacy requirement (0042r2), HI-ALLOC-001.
Rule: Overwrite obsolete index bytes. Deleted .dat payloads follow
HI-ALLOC-001.
Given: A distinctive key present in a leaf and an internal separator.
When: Delete or replace it, compact, split, merge or release a page.
Expect: No stale bytes in unused page space or released page payloads.
Remove obsolete separators. Preserve every required live copy, including
equal keys for other records, and all necessary allocator metadata.
Decision: adopt for index implementation. This concerns logical file
bytes. Media sanitization, backups and WAL retention are separate.
Test: Inspect raw pages after reopen, including a shorter replacement,
the last duplicate, page reuse and an injected failed scrub. A failed
write must not report success. Include a dirty slack case in bcheck.

### CIS72-ALLOC-006

Source: 6-5, 8-60 (issetunique), 8-64 (isuniqueid), D-2.
Rule: Each file starts at 1. The caller stores the issued value in
the record. A lower starting value cannot rewind the sequence.
Both operations are recoverable and excluded from transaction undo.
The reference stores four bytes at dictionary offset 45.
Given: A new file, then a request to start at 10000.
When: Request a number, lower the starting value and request another.
Expect: 10000 then 10001. A rolled-back insert cannot release an ID.
Decision: use uint64_t. Keep the physical record ID and its reuse
policy unchanged. See CIS72-ALLOC-005.
Test: Check separate files, two serialized handles, slot reuse,
reopen, exhaustion and failed I/O. Test rollback and redo with WAL.

### HI-UNIQUE-001

Source: CIS72-ALLOC-005/006, DAT-HEADER-2.
Rule: isam_unique_id issues 1 through UINT64_MAX per file.
isam_set_unique raises the next value to at least the supplied
positive floor. It never issues a value or moves backwards.
Given: Two open handles used serially and a second independent file.
When: Alternate handles, reuse slot 1, reopen and exhaust the range.
Expect: No repeats on the first file. The second starts at 1.
On exhaustion return EOVERFLOW. On failure preserve output.
Decision: adopt with caller serialization. No automatic key insertion.
Test: check_unique_ids(), check_dat_header() and bcheck_test.sh.

## HI-DEF-001 (0043a) Fixed index definition

Accepted Highlander rule. See DESIGN.md, DEF-1 and CIS72-IDX-001
through 006. A slot identifies its index by position and stored ID.
An empty slot is all zero. A populated slot describes 1 to 16 parts.
Encode an unfinished zero-part index with EINVAL and leave the
destination unchanged. Decode into an unused schema slot. Invalid
bytes give EIO without publishing any part of the definition.
An allocation failure preserves errno.

Acceptance tests compare literal bytes in both directions, cover all
64 IDs, a secondary without a primary, mixed directions, resolved
integer order, maximum part count, fixed-prefix boundaries and holes.
Reject wrong IDs, invalid types, widths, orders, directions, flags,
counts, overflow and nonzero padding even with NDEBUG.

Future file contract (not implemented here). Removing .idx must
preserve the information needed to rebuild every index given the
required comparison rules. Test reconstruction on a closed copy,
including deleted slots, ID allocation and eventually variable data.

## HI-DAT-PREFIX-001 (0043b)

Accepted Highlander rule per DAT-HEADER-3. A new empty .dat is
32768 bytes. Validate its exact bytes, first and subsequent slots,
delete, reuse and independent reopen. Reject v2 with ENOTSUP.
Reject a truncated v3 prefix, nonzero unused metadata or partial
slot with EIO. Check both ends of the definition and reserved
regions. Test failed prefix extension, cleanup, short reads and
injected errors. Both checkers must leave damaged files intact.

## HI-DEF-002 (0043c) Persist the complete fixed schema

Accept zero or more complete DEF-1 definitions. Reject incomplete
definitions with EINVAL before creation. After freeing the input
schema, verify independent disk bytes and reopen. Validate both
primary and secondary-only cases. Check failed writes and cleanup,
corrupt definitions, the reserved tail and retry after failed open.
Both checkers must reject malformed definitions with EIO.

Indexed deletion by slot and mutations on duplicate indexes
return ENOTSUP without writes or a published ID. For unique indexes,
reject duplicate keys with EEXIST before writing. Keep the file
usable. Application IDs remain independent.
verify normal writes resume. Application IDs remain independent.

## HI-DEF-003 (0043d) Read-only schema discovery

Given an open file, isam_file_get_schema returns its non-NULL,
file-owned schema, including when no index is defined. Repeated
calls return the same pointer until the handle becomes closed.
A close refused with EBUSY preserves the borrow. Do not free the
result or use it after the file becomes closed.

Test discovery after exec using only the public schema API. Check
record bounds, all IDs, gaps, flags, part order, offsets, lengths,
types, direction and resolved byte order. Also verify the schema
after a failed open followed by a successful retry.

## ISAM-03: Concurrency and administration (0044a2, revised 0051h)

### C-ISAM 7.2 reference (October 2001, 000-7897B)

1. Pages 4-11 to 4-12, Manual Record Locking and Waiting for Locks.
   isread with ISLOCK requests a record lock. The manual describes
   waiting with fcntl locking and illustrates deadlock with two
   processes acquiring records in opposite orders. File locking can
   block an unrelated update to another record.
2. Pages 5-9 to 5-12, Data Integrity and Locking. Modified records
   stay locked until iscommit or isrollback. isrelease can release
   unmodified records. A transactional read alone need not lock a
   record. The manual warns that an unlocked reader can observe a
   temporarily inconsistent view. A transaction can span files.
3. Page 5-8, isrecover, describes recovery from a backup of the
   files sharing a log and the corresponding log. Page A-3 describes
   bcheck prompting to rebuild damaged indexes from data records.
   These passages do not specify an online snapshot algorithm or
   the internal protocol used during a concurrent tree split.

4. Pages 4-8 to 4-9 and 8-44. isopen with ISINPUT opens one file
   for reading. ISEXCLLOCK requests exclusive use. Manual islock
   allows other programs to read while preventing their updates.
   HI-CON-006 adds a coordinated environment-wide transition.
5. Pages 5-10, 8-23, 8-39 and 8-47. Manual islock permits reads
   but excludes other writers. A modified file stays locked to
   transaction end. iscommit records completion and releases locks.
   Changes take effect during the calls. isread without ISLOCK can
   read locked data. ISLOCK requests record protection and a lock
   conflict can return ELOCKED without ISWAIT. The manual does not
   specify how old unique keys are protected during rollback.

### Highlander acceptance cases

Accepted targets, unimplemented. Coordinate worker threads with
barriers. Use a second process to test ownership and restart. A
watchdog detects hangs. Timing alone cannot establish overlap.

#### HI-CON-001 File ownership across handles (0051h)

Supersedes the 0044a2 requirement for independent writers in one
file. Pause A after updating record 100 and releasing physical
latches. B must get EAGAIN updating record 200 through another
handle to the same logical file. A third transaction must be able
to commit on a disjoint file while A remains paused. Roll back A,
retry B in a fresh transaction and verify both files and indexes.
Repeat with A committing. Include a large write set and check that
all locks are released on each successful transaction end.

#### HI-CON-002 Ownership and contention (0051h)

Acquire shared or exclusive file locks on demand. Test compatible
readers, repeated acquisition and sole-reader promotion. Race two
promotions while both readers retain their locks. Both must fail
with EAGAIN if neither has rolled back. No reader loses protection
during promotion. After a conflict require rollback before retry.
Repeat with A and B acquiring two files in opposite order. Neither
may wait for the other to finish or commit a partial transaction.

Race two inserts of a previously absent unique key. Only one may
commit. Rename boa to bjorn in A. B's insert of boa must fail with
EAGAIN before A finishes. On a fresh retry expect a duplicate after
A rolls back and success after A commits. Repeat with deletion and
with keys equal under the index comparator.

#### HI-CON-003 Atomic multi-file transactions (0051h)

Provide ACID transactions across files within one environment for
protected access. Use a synthetic user and comment cascade. Protect
the parent check and insert in one transaction. Race deletion with
an insert for that user. No committed orphan may remain. A different
user can still conflict on the same file. Verify successful retry
after release. Inject failures between files and during index
maintenance. Check records and indexes after rollback and recovery.
Explicit dirty reads opt out of isolation as specified in HI-CON-007.

#### HI-CON-004 Owner death and recovery

For shared readers and exclusive writers see HI-ENV-001. A
conflicting owner must fail without changing any files. Test
handover after close. Kill the writer during an uncommitted change
and again after an acknowledged commit. Recover exclusively.
Interrupt a rebuild, restart and repeat recovery. Compare live
records, ID state, free slots and ordered indexes with the committed
reference state. Check that a new owner can resume writes safely.

#### HI-CON-005 Online backup and checking

While writers commit across two files, take an online backup and
run read-only bcheck on consistent snapshots. Pause the scan and
verify that independent writes can complete. Restore the backup
into a clean environment. Each snapshot must reflect one committed
point in time across its files, including corresponding data and indexes.
Reject a mixed pre-commit and post-commit pair. Verify that bcheck
reports a deliberately damaged index in a disposable snapshot
without altering it. Separate repair and rebuild may exclude other
access to the affected files for the duration of maintenance.

#### HI-CON-006 Read-only transition

This future freeze retains the exclusive claim. It is separate
from opening a shared read-only environment in HI-ENV-001.
Pause a writer and request read-only mode. Reject new writes while
the existing writer drains. Test both commit and rollback. Report
success only once no writer remains. Reads must continue. Verify
that record changes, ID reservations and schema changes fail with
EROFS on existing and new handles while frozen. Verify normal writes
after an authorized return to read/write mode.

#### HI-CON-007 Protected and dirty reads (0051h)

1. Pause A after a completed update before commit. A protected
   read by B must fail with EAGAIN, even for another record in the
   file. An explicit dirty read can return A's new value. Roll A
   back and verify that a fresh protected read sees the original.
   Repeat with commit and verify the new value.
2. In one transaction protect a lookup in file X, including a miss,
   and read Y dirty. A competing writer can modify Y but must get
   EAGAIN on X. Reading X dirty must preserve the earlier lock.
   Repeat in a write transaction with an exclusive lock on X.
   Verify that the owner can read its own changes through both calls.
3. A protected read outside a transaction requires no begin or end.
   Pause during the copy, check that a writer conflicts, then allow
   the write after return. Repeat with a lookup that finds no record.
4. Interleave dirty reads with partial transfers, splits, deletion,
   rollback and slot reuse. Verify complete record images and valid
   key/ID pairs, or a valid miss or error. No stale page access,
   torn reads or bypass of HI-IDX-005. Include duplicate keys on
   different pages and a cursor paused between calls.

## ISAM-04: Worker access before transactions (0051i)

Acceptance cases for ordinary calls in one open environment.
Use the 0051h file boundary. No transaction calls or WAL required.
Each successful call must have an effect consistent with a serial
order respecting non-overlapping calls on the same file. A sequence
of calls such as get followed by update is not atomic.

### HI-MT-001 Handle ownership and lifetime

Use a separate file handle per worker per open file. Keep cursors
and borrowed schema references within the owning handle's lifetime.
Race opens of the same pair through equivalent paths. Check that one
worker closing its handle cannot invalidate another worker's schema
or cursor. EBUSY on a borrowed handle leaves it open. Inject failed
open and close callbacks. Check clean teardown and subsequent reopen.
Exercise aliases of both components and reject a mismatched pair
sharing one component with an active pair. Race open with a paused
append. No handle may validate a transient partial slot.

0051k covers concurrent handle lifetime in isam_handles_test and
identity errors in isam_wrap_test. Reject the same component used
twice with EIO and conflicting active pairs with EBUSY. A failed
open must release its reference without masking the original error.
0051l pauses after writing only the live byte. A second open
encounters the busy pair latch and validates the completed slot.

### HI-MT-002 Allocation across handles

Pause A before the first write using a synchronized I/O fixture.
Have B start the same operation through a second handle. Coordinate
at the operation boundary, never require both workers to enter the
protected I/O path together. Release A and check both results. Use
barriers or condition variables for ordering and a watchdog for
hangs. Do not infer exclusion from elapsed time. While A is paused,
complete an operation on another file.

1. Start empty. Expect two distinct application IDs (1 and 2) and
   two distinct slots (1 and 2). Check each returned slot against
   that worker's payload. Close, reopen, verify both and issue ID 3.
2. Race isam_set_unique with issuance. Accept either serial order.
   Never rewind or repeat. Race two issuers at UINT64_MAX. Exactly
   one succeeds and the other reports EOVERFLOW without publishing.
3. Repeat inserts with one deleted slot. Reuse it once and append
   once. Race two deletes of one live ID. Expect one success and
   one ENOENT. Verify the free list and neighboring records.

### HI-MT-003 Record and cursor visibility

Force short transfers and pause in the middle of replacing a record.
A successful get returns a complete old or new payload. Race update
with delete and reuse. Check the observed order against whole calls.
Exercise both physical scan directions during append and deletion.
Between positioning and get, delete the current slot. Expect ENOENT,
then the new occupant after reuse, as required by the physical API.
Qualify concurrent indexed inserts separately before release.

0051l evidence for HI-MT-002 and HI-MT-003: isam_mt_test checks
allocation conflicts, reader overlap, lock errors and contention
during a 3+5 byte update with get and cursor positioning. The
mixed worker model covers competing CRUD. In 0051j3 two readers
scan in opposite directions while another handle deletes, reuses
and appends. Check a separate position across deletion and reuse,
including unchanged output scalars on ENOENT. Two more handles
issue application IDs. Verify each pair and the next ID on reopen.

### HI-MT-004 Shared failure and qualification

Pause a mutation after partial progress, then fail a later transfer.
Preserve the original error. A competing handle must never consume
the damaged state. Apply HI-IDX-005 before admitting another call.
Test an index push failure after marking a slot deleted and a failed
ID sync. Check that close and reopen cannot silently resume service.
Deleting an absent ID must leave the pair usable.
0051m covers active handles only. Reject subsequent access with EIO
after an operation attempts a write and fails, even if the backend
reports no progress. Close remains available. Retaining failures
after last detach and handling reader corruption belong to 0051m2.

Run seeded mixed CRUD with independent worker logs. Reconcile each
successful ID, slot and payload against the model after joining.
Use controlled schedules for conflicting writes where completion
order alone is ambiguous. Reopen and run paired bcheck after clean
runs. Race detectors supplement these checks. Two positional writes
to the same disk offset can lose data without a C memory race.

0051j4 exercises HI-MT-001, HI-MT-002 and HI-MT-004 across four
tables. While an update and an opener contend on users, require
CRUD on comments and close/open on posts to finish. Use separate
handles, verify independent ID streams, check each pair and verify
the live records after reopening. See isam_mt_multi.c.

## Independent environments and diagnostics (0051j9)

### CIS72-ERR-001 — system call failures

C-ISAM 7.2, isam.h, F-5 to F-6 (PDF pages 347 and 348). For
system call failures iserrno carries the system error. iserrio
adds the operation code to the file code. For example, IO_WRIT
(0x50) plus IO_DAT (0x02) yields 0x52. F-6 declares both as
external integers. isrecnum is a record number, not an I/O offset.
The log memo layout includes LG_ISERRIO (D-10 to D-11). These
definitions do not specify thread isolation or a logging policy.

HI-ENV-001 and HI-ERR-001 are implemented. Failure retention and
qualification remain pending.

### HI-ENV-001 — ownership and isolation (0051k2)

| Existing directory owners | New read-only | New read/write |
| --- | --- | --- |
| None | Success | Success |
| One or more read-only | Success | EBUSY |
| One read/write | EBUSY | EBUSY |

Apply the matrix to separate opens in one or more processes.
Keep the winner open until both contenders have returned.
Use directory aliases and repeat after exec. After one of two
readers closes, the writer must still fail. Verify handover on
last close, including a failed close that consumed its descriptor.
Kill an idle writer and reclaim both directory and pair. Test
recovery from interrupted mutations separately in HI-CON-004.

Read-only mode requires O_RDONLY for both components and no
creation of side files. Verify schema discovery, get and cursor
access. Reject create, insert, update, delete, unique ID allocation
and raising the next ID with EROFS. Check unchanged outputs, data
and next ID. Open a fresh handle in the other mode.

Use two roots, nested paths, hard links and symbolic links.
Before metadata reads reject conflicting active claims on either
component. Verify the second worker retains both guards after
the first closes. Inject failure at each claim and guard close,
then retry. Test the CLI with shared and exclusive owners.
See check_env(), isam_handles_test, isam_wrap_test and
bcheck_test.sh. Copy a record between different schemas under
the same table name in independent directories. Remove write
permissions on the source and verify both records after the copy.

### HI-ERR-001 — error context (0051k3, 0051k4)

Synchronize two workers after different injected failures, before
either inspects the result. Check the original errno, operation,
component and offset on each thread. Distinguish a failure at
offset zero from a failed sync with no offset. Inject a cleanup
error after the primary fault. Repeat inspection without changing
errno. Follow an I/O failure with an absent record and verify that
ENOENT cannot be mistaken for the previous transfer failure.

Exercise a short transfer after EINTR, zero progress, an index
read at zero, a data write inside a record and a cursor read.
Check that a missing file has open context but an absent slot
does not. Fail cleanup after both an I/O error and a logical
rejection. Verify that a third thread retains its own diagnostic.
See isam_error_test.c. The wrapped tests in isam_wrap_test.c
distinguish identify from size, both lock guards, both worker
descriptors, guard closes and directory ownership failures.

Use two environments on one thread, then both environments in
opposite order on two synchronized workers. Check cause after
changing errno. Clear one entry and recheck the other. Keep the
main thread diagnostics across worker exit and verify fresh state
for new workers and environments. Destroy a closed environment
from a different thread. Inject key creation, allocation
and binding failures. A lost diagnostic must preserve the primary
error. Check cleanup under Memcheck.

### HI-ENV-002 — failure lifetime (0051m2, deferred)

Extend HI-MT-004. Disable allocation after opening. Fail a mutation
after partial progress. Inspect the first cause after worker exit,
last detach and before environment close. On restart require
ordinary access through aliases to remain blocked. Verify cleanup
and administrative checking still work. Close the environment and
check for leaks. No process-wide state survives to protect another
instance. Test a fresh owner on a separately verified fixture.

Have two readers encounter corruption under shared latches. Require
bounded completion, one retained first cause and rejection of later
ordinary access. Also pause an opener before validation and publish
failure before it acquires the latch. It must not admit a handle.

### HI-ENV-003 — qualification and startup

In 0051n run eight independent environments with eight workers
each as an optional stress test. Inject ENOSPC after partial
progress in one. While it is stalled require the other seven to
complete CRUD and open/close calls. Use barriers and a watchdog.
Reconcile each healthy model after reopen and run paired checks.

At Beep integration, give the service a missing table, mismatched
schema or damaged index, one case at a time. Require startup to
fail before serving any requests if validation fails. Test a clean
database as a control. Keep HI-CON-004 recovery tests separate.

## Variable-length records (0051j8)

### CIS72-VAR-001 — C-ISAM behavior

Sources: 1-5 to 1-6, 1-19 and isbuild (8-16 to 8-17). With
ISVARLEN, isreclen supplies the fixed minimum and the build
argument gives the maximum total length. The manual gives
1..32510 fixed bytes and 2..32511 total bytes. It describes
a smallest record of one fixed and one variable byte, yet its
example gives 84 as both fixed length and minimum for a maximum
of 1284. Do not infer an empty-tail encoding from this example.

isopen reports the maximum in isreclen (8-45). isread returns
the actual length there (8-47). Supply the actual length for
isrewcurr (8-53 to 8-54) and iswrite (8-68). Only fixed bytes
can be indexed (3-8). Locking follows the fixed-record rules
(4-7). After shrink, isrollback restores the original logical
record, possibly at a different location (5-7). Losing .idx
can destroy variable data (1-6, 6-11). Neither bcheck nor
iscluster can reconstruct missing application bytes.

### Highlander acceptance plan

These are planned tests. Keep the existing ENOTSUP creation test
until variable files are supported. Write failing tests for each
stage before implementing it. Physical expectations below assume
the candidate layout in DESIGN.md and need review with it.

#### HI-VAR-001 — byte layout and limits

Compare hand-built bytes for empty files, slots, allocated blocks
and both terminal and linked free blocks. Include a sparse offset
above 4 GiB. Check every class boundary at capacity minus one,
capacity and capacity plus one against an independent table.
Expect the smallest fitting class for a fresh allocation, no
block for zero and rejection above the limit. Check arithmetic
near the largest representable offset without growing a real file.
Invalid requests must leave all components unchanged.

#### HI-VAR-002 — record behavior and reuse

Use the 84..1284 example. Round-trip 84, 85 and 1284 bytes with
embedded zeros by ID and cursor, also after independent reopen.
Reject 83 and 1285. Check ENOBUFS one byte short, unchanged
output length on failure and untouched spare capacity on success.
Accept a key ending at byte 84 (one-based). Reject one crossing
into byte 85. Tail changes must leave extracted keys unchanged.

Start without a tail. Grow to 734 tail bytes, shrink to one and
regrow to 736 at the same offset. At 737 expect relocation and
exactly one released block. Return to zero, delete and reuse the
slot. Verify no old tail is returned. Free two blocks of one
class and one of another. Reopen, reuse in LIFO order within
each class and check that EOF stays fixed. Repeat with a live
neighbor and compare its complete bytes after every transition.

#### HI-VAR-003 — read-only consistency checks

Start each case from a clean copy. Flip the allocation bit alone,
set unknown bits, damage the CRC, length, class or owner,
truncate a header or extent and append stray bytes. Forge aligned
links inside a payload containing a plausible header. Exercise
a self-link, longer cycle, wrong list, duplicate reference,
unlisted free block, orphan allocation and a deleted slot still
pointing to a block. Require bounded failure and byte-identical
files after checking. Include a valid terminal free block and a
zeroed orphan header. Also test an unlinked free block of class
zero with a valid CRC to isolate the membership check.

#### HI-VAR-004 — failures and worker access

For 0051m2 use the existing pair first. Pause a writer after a
successful mutation, queue a reader on another handle and fail
the next I/O. Preserve the writer's error. The reader must fail
without observing the partial change. Try a new handle and reopen
after last close in the same environment. Neither may bypass
HI-IDX-005. A rejected request before mutation leaves the file
usable. An unrelated table must continue to make progress.

Repeat with .var. Inject short transfers, ENOSPC, read, write
and sync failures at each step of append, reuse, relocation and
release. Require correct completion for recoverable short I/O.
Fail immediately before and after redirecting record 17 in the
DESIGN.md example. On intact headers expect opposite orphan
offsets (4848 before, 4096 after). Never select a winner by ID.
Use a fresh fixture per fault. Require the same failure policy
for each component when partial changes are possible.

Run seeded workers with separate handles, conflicting resizes,
deletes and reuse. Force two workers to compete for one free
head. Exactly one may consume that block. Use barriers for known
orders and a watchdog for hangs. Compare lengths and complete
payloads against an independent model after clean reopen, then
run bcheck. Include fixed-file regression and optional jitter,
TSan and Helgrind runs.

#### HI-VAR-005 — later rebuild and recovery

Remove .idx from a closed copy. Ordinary open must fail. Once
offline rebuild exists, compare all records, keys and IDs with
the original. Missing required .var must never mean empty tails.
When WAL exists, interrupt each relocation phase and test commit,
rollback and repeated recovery, including shrink followed by reuse.
Compare logical bytes with the expected transaction outcome and
check ownership independently of physical placement.

#### HI-VAR-006 — header damage and reuse (0051j9)

Verify independent CRC16 vectors for live and free headers. Flip
each of the 128 bits separately in each fixture. Reject every
single-bit change before following a link or exposing bytes.
Recompute the CRC on malformed fixtures to exercise semantic checks.
A plausible stale header can pass a CRC. Do not claim otherwise.

Fill a block with a recognizable pattern. Shrink a 700-byte tail
to 520 bytes in place. Flip the length bit that gives 648 without
changing the CRC. Reject the read without exposing the old suffix.
For reuse, free a 530-byte tail and insert 520 bytes in its class
under the proposed schedule. Verify the offset is reused and old bytes
never appear in the returned record.

#### HI-VAR-007 — space usage and interrupted writes (0051j9)

Cycle a fixed population through successive classes, deleting
each population before the next. Record live bytes, allocated
capacity, free bytes and EOF separately. Repeat one class and
check reuse without growth. Include a large tail shrunk to one
byte. Measure before revising allocation policy.

On disposable copies, kill a writer at controlled relocation
boundaries. Record what the checker detects and what remains
ambiguous before WAL. Process death does not simulate power loss.

## HI-PROF-001 — optional worker profiles (0051k5)

Measure only the mixed worker loops of mtstress and mtmulti. Keep
the normal library and workloads unchanged. Run the existing data
checks. Test counts independently of clock resolution and scheduling.
For mtstress expect one file latch acquisition per operation and
no sync. For mtmulti count the writer routes and ID batches. Require
one latch per ID and one sync per block per file (0051k9). Test
refill at round 257 on the three busiest files. Exclude setup,
controlled probes, joins, verification and the extra IDs on reopen.
Check that measured intervals fit in worker lifetimes. Preserve
errno. Never require a particular speed or ranking in a test.

## HI-PROF-002 — sync, latch hold times and scaling (0051k6)

1. Compare fsync, fdatasync and a labelled non-durable control in
   profile_multi only. Reject unknown modes before setup. Count each
   measured ID exactly once. Keep real sync outside the measured loop.
2. Match acquisition and hold counts per worker, including direct open
   and cursor calls. Report holds separately from nested I/O. Verify
   merged histograms and percentile bounds with known samples.
3. Scale mixed CRUD from one to 32 workers at fixed total work.
   Verify the same operation counts, replay, paired check and reopen
   for every run. Keep the original fixed-role workload available.

### HI-API-001 Public handle lifetime (0051k8a2)

Open returns an owned environment, file or cursor, or NULL with the
original errno. An unsuccessful allocation must leave no ownership.
Check ENOMEM, failed opens and late close failures. Check that file
diagnostics survive in the environment until the next fallible call.
Close cursors before files and files before the environment. Reject
file close with EBUSY while a cursor borrows it. Otherwise close
consumes its handle even on failure. Schema free accepts NULL.

### HI-API-002 Fixed-length transfers (0051k8a3)

Source: C-ISAM 7.2, isbuild (8-16 to 8-17), isread (8-46 to 8-47),
isrewrec (8-55), isrewrite (8-56) and iswrite (8-68).
The file defines the fixed record size. The caller supplies a
buffer large enough for one record. No length is passed or returned
by fixed-length insert, update, get or cursor get.

Test: In isam_handles_test.c read a four-byte record into five bytes,
append a byte and insert into a five-byte file. Read the original
again and verify the fifth byte survives. Reopen the copy and read
all five bytes. Check exact updates, slot reuse, cursor IDs and
transfer failures in isam_test.c.

### HI-API-003 Build an open file (0051k8a5)

C-ISAM 7.2 isbuild (1-32, 8-16 to 8-18) creates a logical file and
returns it open. isopen (8-44 to 8-45) opens an existing file.
Use isam_file_build for exclusive creation. The caller may free the
schema immediately. The result has the same lifetime and operations
as an opened file. Return NULL and preserve the original errno on
failure. Never remove a pre-existing component.

Test immediate CRUD, independent schema lifetime, duplicate names,
read-only rejection, attachment failures and explicit close errors.

### HI-API-004 Declarative table build (0051m1)

Allow a caller to supply a constant table description to
isam_file_build_from_spec with the same exclusive creation and
ownership rules as HI-API-003. Preserve sparse IDs, composite part
order, direction and integer byte order across close and reopen.
Reject incomplete definitions with EINVAL before creating files.
Keep the incremental schema API public.

### HI-API-005 Exact unique lookup (0052b)

Given a fixed record containing the complete selected key, find it
under one pair read lock. Return the physical slot and full row only
on success. ENOENT for a key miss leaves both inputs unchanged.
Return EIO for a dangling hit or a mismatched key. Preserve I/O errors
and never publish a slot on failure. As with get, discard the record
buffer after a failed payload read or validation. Do not write files.
Test primary, sparse secondary and composite indexes, empty trees,
splits, reopen, read-only access and stale references.

### Indexed cursor acceptance cases (0052c, proposed)

Reference: C-ISAM 7.2 isstart (1-30, 8-61 to 8-62), sequential
access (7-16), isread (8-46 to 8-48). Keep the original behavior
in CIS72-CUR-003 through 005 for comparison. These are planned tests.

1. Insert unique keys 30, 10, 20 in that physical order. Open a
   physical cursor and two independent indexed cursors. Physical
   first returns 30. Ascending first selects 10. Repeated get reads
   10. In a fresh run first then next then get reads 20.
2. Seek GE 12 and read 20, then next yields 30. Seek GE 12 again
   and call next without get. It must still select 30. For 20,
   EQ, GE and LE select 20, GT selects 30 and LT selects 10.
   Reverse cursor direction and verify GE 12 still selects 20,
   next selects 10 and prev returns to 20. Repeat with descending
   key parts, using an independently sorted sequence.
3. A clean miss or exhaustion returns ENOENT and clears position.
   Unpositioned get, next and prev return ENODATA. After a failed
   find, first still uses the index chosen at open. Cover empty and
   single-row trees and both ends. Inject I/O errors during movement
   and get. Preserve the previous position and the original errno.
4. Verify zero and full length select the same composite key across
   noncontiguous fields. Reject unsupported prefixes and oversized
   lengths without movement. Test duplicate-enabled and undefined
   indexes, early close and EBUSY on closing a borrowed handle.
5. Pause A at 20. Through handle B insert 25, then add keys
   above 30 to force a root split
   before A resumes. B must complete while A is idle. A must still
   read 20 and advance to 25. Verify both directions after reopen,
   including read-only access. Do not issue writes during a scan.
6. Before mutable indexed rows ship, delete 20 and reuse its slot
   for another key. A stale get must never return the unrelated row.
   Resume strictly beyond 20. Repeat after a secondary key change.
7. For comments ordered by (user_id, id), resume with GT (7, 20)
   over (7, 10), (7, 30), (8, 1). Return (7, 30) and stop before
   emitting (8, 1). The caller checks user_id. Repeat with the last
   key of user 7 as the anchor. No prefix search is required.

### HI-API-006 Physical cursor reads (0052c2)

C-ISAM 7.2 isread (8-46 to 8-48), isstart (8-61 to 8-62).
Replace separate movement and get for physical scans. Read and
publish the slot under one pair read lock. Allow a NULL slot output.
For two live slots 2 and 4 test every mode from each state below.
A successful read leaves the cursor on the returned slot.

| Before read | FIRST | LAST | CURR | NEXT | PREV |
| --- | --- | --- | --- | --- | --- |
| Open or exhausted | 2 | 4 | ENODATA | ENODATA | ENODATA |
| Start FIRST | 2 | 4 | 2 | 2 | 2 |
| Start LAST | 2 | 4 | 4 | 4 | 4 |
| Read 2 | 2 | 4 | 2 | 4 | ENOENT |
| Read 4 | 2 | 4 | 4 | ENOENT | 2 |

Test failed payload transfer before publication, retry, reversal,
holes, reuse, early close and restart without closing. A deleted
current slot gives ENOENT on CURR but remains a physical anchor.
After a clean scan boundary, clear the position. I/O failures
preserve the position, pending state and caller's slot output.

### HI-API-007 Flag diagnostics (0052c2a)

With the project warning flags, compile a valid combined integer key
and reject direct crossings between unrelated enum families. Exercise
the public header with both compilers. Preserve all encoded values
and verify existing byte fixtures. No new runtime operation.

### Castle Bravo (0052c3, HI-API-006 stress test)

Race four independent physical reads against one mutation per round.
Each result (status, errno on failure, slot and all payload bytes on
success) must match the state immediately before or after that call.
Readers may disagree. No snapshot spans calls. Position with start
in quiet rounds so the selected slot is known even without a payload.
Drain 1021 slots through two free-stack boundaries, refill in LIFO
order and update live rows. Check both scan directions after reopen.

### Castle Bravo indexes (0052c4)

Race two public insert workers with two readers using opposite
index orders. Verify full rows, unchanged miss buffers and permanent
visibility after first publication. Require at least three levels in
both unique trees. Check the pair and all mappings after reopen.

### HI-API-008 Unique indexed cursors (0052d)

Follow C-ISAM 7.2 isstart (8-61 to 8-62) and isread (8-46 to 8-48)
for full-key EQ, GT and GE. Apply HI-API-006 to index order, including
first PREV after start. This supersedes the earlier separate-get
proposal. Verify independent cursors, actual matched keys, descending
order, gaps, reversal, EOF, restart, root splits, read-only reopen,
noncontiguous composite keys, stale hits and retry after I/O errors.
Reject undefined indexes (EINVAL), duplicates (ENOTSUP), unsupported
prefixes (ENOTSUP) and excessive lengths (EINVAL) without movement.

### Castle Bravo traversal (0052d1, HI-API-008)

Use eight independent worker handles. Race two inserts per round
against four directional scans covering both indexes, keyed EQ, GE
and GT reads and a reversing cursor. Check the nearest eligible
published row or a nearer concurrent insert. Require exact slots,
full row contents, clean exhaustion and restart. After reopen walk
both indexes in both directions and verify every row exactly once.

### HI-API-009 Partial key positioning (0052e)

C-ISAM 7.2 isstart (8-61 to 8-62) counts significant bytes in the
key, with zero denoting the whole key. isread (8-47) uses all parts
for keyed reads. This supersedes the short-key guard in HI-API-008
for complete leading parts and prefixes ending inside a byte part.
The cited pages do not specify how to compare a truncated integer.
Keep ENOTSUP for that case and EINVAL for a length over the full key.
Both errors preserve the position, including pending status.

Test EQ and GE at the first matching prefix, GT after all matches,
gaps, both ends, embedded zeros, descending parts, large runs across
subtrees and noncontiguous composite fields. Verify a complete hit
is retained, later reads use full keys and scans can leave a group.

### HI-API-010 Delete by primary key (0052f)

C-ISAM 7.2 isdelete (8-26) selects a row by its unique primary
and removes all its index entries. isdelrec (8-30) addresses a
physical position. Keep physical deletion on unindexed files.
For indexed deletion use isam_record_delete_key with a record
containing the complete primary fields. Ignore other fields.
Require a primary (EINVAL) and unique indexes (ENOTSUP for duplicate
policies). Reject keys wider than 240 bytes with E2BIG.
Missing keys give ENOENT. Validate all secondary hits
before writing. Preserve backend errors and apply 0051m on failure.

Check composite keys, sparse indexes, empty roots, contraction,
reopen, slot reuse, stale deletes from another worker, read-only
access and failures during both removals, marking and free-list
publication. Run paired checks on successful files.

A missing indexed CURR or a changed slot gives ENOENT without
discarding the logical anchor. NEXT and PREV resume strictly beyond
it, also if the pending hit disappears after start. Test reuse at
a different slot and document indistinguishable same-key, same-slot
reuse. No identity guarantee spans calls.

### HI-API-011 Update by primary key (0052g)

Apply HI-IDX-004 to fixed records with a unique primary and unique
secondaries of at most 240 bytes each. Supply the whole new record.
Test a missing primary definition (EINVAL), missing key (ENOENT),
a changed composite primary by slot (EINVAL), a conflict on index 64
(EEXIST) and stale secondary entries (EIO). Expect zero writes.
Check a payload-only update writes no index pages. Observe movement
through independent handles, CURR and NEXT. Reopen and check the pair.
Inject failures during removal, insertion and data replacement.

### Castle Bravo indexed CRUD (0052h, HI-API-010 and HI-API-011)

Keep the insert race. Race four writers against both directions of
both indexes. Delete half the rows and move the remaining names into
a disjoint range. Before reuse, check each missing slot and key, and
each retained row through both indexes. Reinsert and restore while
scanning, then swap roles. Require one live row per original slot,
stable slots across updates and exact contents after reopen.

### HI-UNIQUE-002 Shared reservations (0051k9)

Extend HI-UNIQUE-001. One logical file shares blocks of 16 across
worker handles. Check exact sync counts, independent files, cached
and boundary calls, a racing floor change, exhaustion and failure
before publication. Closing one of two handles retains the cache.
After last close or process exit skip the entire unused suffix.
Check both counter copies, partial writes and a failed sync. Compare
profile counts per file with the 0052h baseline under real fsync.
