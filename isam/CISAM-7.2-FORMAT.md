# C-ISAM 7.2 File Formats

Reference: *C-ISAM Programmer’s Manual*, Version 7.2, October 2001,
Part No. 000-7897B. Local source: `isam-7.2.pdf`. Publisher copy:
<https://publib.boulder.ibm.com/epubs/pdf/7897b.pdf>.

This document records the original C-ISAM layouts. It does not specify
Highlander's representation. Offsets are byte offsets within the named
node, and widths are bytes, as labelled in Appendix D. Values and widths
below are transcribed from the manual; encoding is marked unknown when
the manual does not state it.

## Scope and node context

Appendix D lists dictionary, key-description, remainder-storage, B+ tree,
free-list, and audit-trail nodes as index-file node kinds (D-1). This
document now covers dictionary and key-description nodes (D-2 to
D-4), remainder storage (D-5), fixed and variable records (D-7),
the documented parts of B+ tree and free-list nodes (D-6),
and selected log fields (D-9 to D-12).
Extraction remains incremental.

Chapter 2 says the `.idx` file contains one dictionary block, key-
description nodes, index nodes, and list nodes; it describes the
dictionary as holding pointers to index nodes and other file information
(2-23, “Index-File Structure”). Chapter 2 describes indexes as B+ trees
(2-14, “B+ Tree Organization”). It does not supply additional byte
encoding rules for the fields below.

## Common encoding status

- Offsets and widths are explicitly measured in bytes by Appendix D.
- Byte order for multi-byte values is **unknown** in these layouts.
- Signedness and numeric encoding are **unknown**, except where a
  literal byte value is printed. Do not infer host integer representation.
- Boolean encoding for the localized-index flag is **unknown**.
- Pointer/address units and null-pointer representation are **unknown**.
- The meanings and valid ranges of version, transaction, unique-id,
  locking-method, compression, and collation values are not defined here.
- A width of 4 or 2 bytes is not a claim that the field is a native
  integer of any particular C type.

## CIS72-IDX-DICT-001: Dictionary node

Source: Appendix D, “Dictionary Node,” printed pages D-2 to D-3
(PDF pages 326 to 327). The manual labels the table “(1 of 2)” and
“(2 of 2).” The fields below are contiguous from offset 0 through 110.
The documented fields therefore cover 111 bytes; any remaining node
space or padding is not described by this table.

| ID | Offset | Width (bytes) | Field | Printed value / condition | Encoding or notes |
|---|---:|---:|---|---|---|
| DICT-001 | 0 | 2 | Validation | `FE53` | Literal printed without `0x`; byte order unknown. |
| DICT-002 | 2 | 1 | Number of reserved bytes at start of index node | `2` | Meaning is the printed label; encoding unknown. |
| DICT-003 | 3 | 1 | Number of reserved bytes at end of index node | `2` | Meaning is the printed label; encoding unknown. |
| DICT-004 | 4 | 1 | Number of reserved bytes per key entry, includes record number | `4` | Meaning is the printed label; encoding unknown. |
| DICT-005 | 5 | 1 | Reserved | `4` | Manual labels field reserved and prints value `4`; significance unknown. |
| DICT-006 | 6 | 2 | Index file node length - 1 | `511` or `1023` | Thus node length is 512 or 1024 bytes by arithmetic; whether both are valid across configurations is not explained here. |
| DICT-007 | 8 | 2 | Number of keys | — | Encoding unknown. |
| DICT-008 | 10 | 2 | Reserved | — | Contents unknown. |
| DICT-009 | 12 | 1 | File-version number | — | Version values and compatibility rules unknown. |
| DICT-010 | 13 | 2 | Data-record length in bytes | — | Unit is explicitly bytes; encoding unknown. |
| DICT-011 | 15 | 4 | Index-node number of first key description | — | Pointer target and encoding details unknown. |
| DICT-012 | 19 | 1 | Localized index flag | True or false | Stored representation unknown. |
| DICT-013 | 20 | 5 | Reserved | — | Contents unknown. |
| DICT-014 | 25 | 4 | Index-node number of free data-record list | — | Pointer target and encoding details unknown. |
| DICT-015 | 29 | 4 | Index-node number of free index-node list | — | Pointer target and encoding details unknown. |
| DICT-016 | 33 | 4 | Record number of next record in data file | — | Record-number base and encoding details unknown. |
| DICT-017 | 37 | 4 | Index-node number of next node in index file | — | Pointer target and encoding details unknown. |
| DICT-018 | 41 | 4 | Transaction number | — | Semantics and encoding unknown. |
| DICT-019 | 45 | 4 | Unique id | — | Scope, lifecycle, and encoding unknown. |
| DICT-020 | 49 | 4 | Pointer to audit-trail information | — | Target and encoding details unknown. |
| DICT-021 | 53 | 2 | Locking method | — | Values and encoding unknown. |
| DICT-022 | 55 | 4 | Free group 0 hash pointer | — | Hash organization, target, and encoding unknown. |
| DICT-023 | 59 | 4 | Free group 1 hash pointer | — | Hash organization, target, and encoding unknown. |
| DICT-024 | 63 | 4 | Free group 2 hash pointer | — | Hash organization, target, and encoding unknown. |
| DICT-025 | 67 | 4 | Free group 3 hash pointer | — | Hash organization, target, and encoding unknown. |
| DICT-026 | 71 | 4 | Free group 4 hash pointer | — | Hash organization, target, and encoding unknown. |
| DICT-027 | 75 | 36 | Collation sequence | Used if file has localized index | Exact interpretation and encoding unknown; conditional on localized index. |

### Dictionary-node coverage and unresolved points

The table uses “Index-node number” and “pointer” labels but does not say
whether references are absolute node numbers, byte offsets, or another
unit. It does not define sentinel values, field byte order, or validation
rules. The field at offset 5 is labelled “Reserved” while its Value cell
contains `4`; both readings are retained without assigning a meaning to
that value. The collation sequence occupies 36 bytes according to the
table; its internal structure is not given here.

## CIS72-IDX-KDESC-001: Key-description node

Source: Appendix D, “Key-Description Node,” printed page D-4 (PDF page
328). The rendered table and extracted text agree on the shown offsets,
widths, repeat annotations, and terminal bytes.

| ID | Offset | Width (bytes) | Field | Repeat / printed value | Encoding or notes |
|---|---:|---:|---|---|---|
| KDESC-001 | 0 | 2 | Number of bytes used in this node | Once | Encoding unknown. |
| KDESC-002 | 2 | 4 | Index node for continuation of key descriptions | Once | Pointer target, termination convention, and encoding unknown. |
| KDESC-003 | 6 | 2 | Length of description | Once | Whether this is total, per-key, or another description length is not explicitly stated. |
| KDESC-004 | 8 | 4 | Index node number of root | Repeats for each key | Pointer target and encoding unknown. |
| KDESC-005 | 12 | 1 | Compression flags | Repeats for each key | Bit meanings and encoding unknown. |
| KDESC-006 | 13 | 2 | Length of key part 1; top bit = duplicates | Repeats for each part of the key | Manual explicitly assigns the top bit a duplicate indication; remaining bit layout and numeric encoding unknown. |
| KDESC-007 | 15 | 2 | Position in data record | Repeats for each part of the key | Position origin and encoding unknown. |
| KDESC-008 | 17 | 1 | Data type parameter | Repeats for each part of the key | Parameter meanings and encoding unknown. |
| KDESC-009 | n-2 | 1 | Flag | `FF` | Literal printed; meaning beyond “Flag” unknown. |
| KDESC-010 | n-1 | 1 | End of key-description node | `7E` | Literal printed; node-size relation to `n` is not further defined. |

### Key-description repeat structure and unresolved points

The table groups the root-node number and compression flags under
“Repeats for each key.” It groups key-part length, data-record position,
and data-type parameter under “Repeats for each part of the key.” The
field name “Length of key part 1” is reproduced as printed even though it
is in the per-part group. The manual does not give a symbolic formula for
the size or order of the repeated groups, or explain how the node's
`Number of bytes used` and `Length of description` relate to the final
two marker bytes. Those relationships remain unknown here.

The table says the top bit of the two-byte key-part length indicates
duplicates. It does not define whether that bit is included in the
reported length, how duplicate status is applied across composite key
parts, or the remaining bit representation. Compression-flag meanings,
data-type parameter values, record-position origin, and continuation
chain termination are also unspecified on D-4.

## CIS72-DAT-FIXED — fixed-length data records

Sources: 1-37, D-7 (figure D-1, PDF page 331).

For a fixed payload length r, the data file is a sequence of
r+1-byte slots without a separate data-file header. Record length
is kept in the index-file dictionary. Offsets within each slot:

| Offset | Bytes | Meaning |
| ------ | ----- | ------- |
| 0 | r | Application data |
| r | 1 | Live marker 0x0a; deleted marker 0x00 |

The manual does not say that deletion scrubs the complete payload.

## CIS72-DAT-VAR — variable-length data records

Source: D-7, Figure D-1 (PDF page 331). For a file with variable
records the fixed portion has length r. The following offsets
are relative to the start of a data slot.

| Offset | Bytes | Meaning |
| ------ | ----- | ------- |
| 0 | r | Fixed portion |
| r | 1 | Delete flag, zero for deleted |
| r+1 | 2 | Valid remainder bytes, possibly less than allocated |
| r+3 | 1 | Slot number of the first remainder fragment |
| r+4 | 3 | Remainder node number |

The last two rows split the four-byte locator. The resulting
stride is r+7. Follow the node number into .idx and select the
slot there. D-7 does not specify byte order or an empty locator.

## CIS72-REMAINDER — remainder-storage node

Sources: D-3, dictionary entries DICT-022 through DICT-026,
and D-5, Remainder-Storage Node (PDF page 329). The dictionary
has five four-byte group pointers at 55, 59, 63, 67 and 71.
For a node of n bytes, D-5 gives the following layout.

| Offset | Bytes | Meaning |
| ------ | ----- | ------- |
| 0 | 2 | Reserved |
| 2 | 2 | Constant 7E26 |
| 4 | 4 | Forward link in hashed free list of remainder pages |
| 8 | 4 | Backward link in that list |
| 12 | 2 | Available space (printed value 4, significance unclear) |
| 14 | 2 | Offset of free space |
| 16 | 4 | Pointer to further remainder space, if any |
| 20 | 1 | Flags |
| 21 | 1 | Allocated slot count |
| 22 | 1 | Free-list hash group |
| 23 | varies | Data storage |
| follows data | varies | Free space |
| follows free space | 4 each | Slot entries in order from lowest to highest |
| n-6 | 4 | Highest entry, included in the preceding group |
| n-2 | 1 | Type 7C |
| n-1 | 1 | Reserved |

The table does not resolve slot numbering, entry packing, group
thresholds, fragment placement, continuation encoding or compaction.
It does not suffice to implement a compatible remainder reader.

## CIS72-BTREE-NODE — B+ node

Source: D-6, PDF page 330, B+ Tree Node, checked against the
rendered page. See also 2-14 to 2-22 and 2-26 to 2-29. Offsets
below retain the printed expressions. The brace spans offsets 2
through the pointer row. This group repeats for each key entry.

| ID | Offset | Width | Interpretation |
| --- | ---: | ---: | --- |
| BT-01 | 0 | 2 | Number of used bytes |
| BT-02 | 2 | 1 | Prefix count when compressed |
| BT-03 | 3 | 1 | Trailing blank count when compressed |
| BT-04 | 4 | k | Key bytes, possibly compressed |
| BT-05 | 4+k | 2 | Duplicate information when compressed |
| BT-06 | 6+k | 4 | Data record reference, high bit possibly marks a duplicate |
| BT-07 | N-2 | 1 | Tree number |
| BT-08 | N-1 | 1 | Level, with zero identifying leaves |

The table gives no general stride for entries. It does not make
clear whether N is the allocated length or the used length here.
The width k is symbolic. Do not assume that a count is physically
present when its compression option is off. Page 2-29 describes
a repeated key being replaced by two bytes. Adding two bytes to
every stored key would be an unsupported reading of the diagram.

Page 2-16 distinguishes child pointers from leaf record references.
D-6 does not identify the encoding of the internal pointer, the
optional final unkeyed child or the exact duplicate flag bits.
Sibling links, prefix restart rules and duplicate ordering cannot
be inferred from this table. These observations are insufficient
to construct a binary-compatible decoder.

## CIS72-FREE-NODE — free-list structure

Sources: 2-22 to 2-24, D-6 (PDF page 330), checked against the
rendered page. Chapter 2 explicitly describes chained index-file
blocks that hold the numbers of available index blocks. An empty
index node can be reclaimed; allocation consumes available index
blocks before extending the file.

D-6 documents the following *literal layout facts*, with n
denoting the used-node length:

| Offset | Bytes | Meaning |
| ------ | ----- | ------- |
| 0 | 2 | Used length n |
| 2 | 4 | Compression-related leading-byte count (unclear) |
| 6 | n-8 | Compression-related trailing-blank count (unclear) |
| n-2 | 1 | List kind: 0xff data, 0xfe index |
| n-1 | 1 | List-node marker 0x7f |

The printed table really does contain the compression descriptions.
They do not straightforwardly explain a free-list block's contents.
Do not reinterpret offset 2 as a chain pointer or offset 6 as an
array of free IDs without independent evidence. Exact chain links,
entry encoding, capacity, termination convention and list ordering
remain unknown. The prose establishes the behavior but does not
resolve these layout ambiguities.

## Allocation cross-reference

The existing dictionary entries DICT-014 to DICT-017 document
separate heads for available data records and index nodes and
next allocation identifiers. See also 1-37 and 2-22 to 2-24
for reuse behavior, and Appendix A (A-5 to A-7) for checks and
recreation of a data-record free list.

## CIS72-LOG-001 — transaction log observations (0051k5)

1. D-9, Figure D-3 and the following definitions. The header
   identifies the transaction and operation. The diagram labels
   space reserved where the definitions describe LG_PREV and
   LG_PREVLEN. Whether the link is transaction-local is unclear.
2. D-10. Image records identify the open file and record number.
   UPDATE carries both lengths and both record images. No physical
   tree-page images are specified for ordinary record changes.
3. D-11. LG_PAGESIZE gives a default log buffer size of 4096.
   LG_CKPOINT is type 11. R_NOTRANS mentions recovery outside a
   transaction. These definitions do not establish buffer ownership,
   checkpoint contents, autocommit or a durable flush protocol.
4. D-12. Recovery structures associate transaction IDs with log
   locations and map original descriptors to reopened files.
5. Pages 5-7 to 5-8 and E-5 to E-6 describe shared logging and
   rollforward from backup. This does not specify in-place crash
   recovery. See also islogopen (8-41) and isopen (8-44 to 8-45).

## Not covered in this task

Audit formats and a complete byte-level log specification.
Exact free-list entry and chain encoding remain unknown.
