# Highlander ISAM

Working name `isam`. This module is in the specification phase.
Read [AGENTS.md](../AGENTS.md) and [TODO.md](TODO.md) before starting.
The first task is to extract C-ISAM 7.2 behaviour and file formats.

## Purpose

Build a small, linkable GNU C17 library for indexed record access.
An application supplies bytes, lengths and key definitions. The
library handles storage, navigation, indexes and transactions. A C
program should be able to use it without SQL or a database server.

Develop and test the library independently of Beep. The first intended
consumer is `beepdbd`. Preserve its application contracts and existing
data while the library is under development.

## How to use the reference

Use the [C-ISAM Programmer's Manual, version 7.2][manual] as the
functional reference. Record what it says before choosing what to
keep, change or omit. C API, ABI and on-disk compatibility are
separate decisions. None has been promised.

Keep three kinds of information distinct.

- `CISAM-7.2-FORMAT.md` will describe the original bytes on disk.
  Cite the printed page for each layout. Mark unknowns explicitly.
- `REQUIREMENTS.md` will pair observable behaviour with acceptance
  tests. Record the source and our decision for each requirement.
- `DESIGN.md` will record our choices, alternatives and deviations.
  Add it as decisions are made. Keep open questions visible.

For example, C-ISAM supports variable-length records. Its data file
stores a fixed part and metadata. The variable bytes reside in the
index file (1-5 to 1-6, D-5 and D-7). A separate `.var` file would
change the physical layout while preserving that capability.

## Requirements from the discussion

- Support CRUD on fixed- and variable-length records. Maintain every
  affected index as part of the same atomic change.
- Use persistent B+ trees with bounded working memory. Support
  primary and secondary indexes, unique and duplicate keys,
  composite keys, range searches and navigation in both directions.
- Reuse freed record slots and index pages safely. Distinguish a
  reusable storage address from a persistent application identity.
- Support concurrent callers from multiple reader and writer threads.
  Several workers may call `user_add()` while others call `user_get()`.
  Serial execution of write transactions is acceptable.
- Keep reads consistent from index lookup through record retrieval.
  A transaction must see its own writes. Other callers must never
  see a partially published transaction.
- Support commit, rollback, recovery, checkpoints, backup and restore.
  Include multiprocess use and replication in the requirements work.
- Provide a standalone consistency checker in the spirit of `bcheck`.
  Make checking read-only by default. Treat repair as a separate,
  explicit operation.

## Proposed design and open questions

- Place byte I/O behind `io_ops` with a context, logical file ID,
  offset, buffer and length. Use the same record and tree code with
  disk, memory, transactional and fault-injection implementations.
- Consider `.dat` for fixed data, `.var` for variable data and `.idx`
  for rebuildable indexes. A complete rebuild also needs the key
  definitions, ordering rules and live record identities. Decide
  where these survive loss of the index file.
- Define field widths, byte order and format version explicitly.
  Keep compiler padding and native pointer sizes out of the format.
  The application owns the representation of its payload.
- Start by evaluating one writer mutex held for the whole write
  transaction, private staged changes and a short publish phase.
  Decide how long a cursor sees a stable view, how lock upgrades
  work and how processes recover after a lock owner dies.
- Compare per-thread log buffers feeding one ordered redo WAL with
  separate WAL files. Define commit order, durability, checkpoint
  and log retention rules before choosing. Account for tree splits,
  allocation and free lists as well as record bytes.
- Evaluate a logical change stream for replication and rebuilding.
  Specify record identity, complete images, deletes and the required
  history or snapshot. Recovery, undo and rebuilding an index have
  different input requirements.

## Boundaries

Later, a database service managed by `meta_process` can own startup,
checkpointing, error handling and orderly shutdown. Connection
workers call the library directly. Beep keeps its existing RPC layer.

Full-text search can use an inverted index above ISAM. Media storage,
content deduplication and perceptual matching belong above the record
API. Include their consistency needs in transaction and backup tests.

## Development rule

**Do not implement anything that cannot be tested.** Write the test
first. Assert programmer preconditions and internal invariants without
side effects. Report corrupt input, allocation failures and I/O errors
through normal error paths, including in release builds.

Use Highlander's GNU Make build and embedded `CHECK_*` tests. Measure
before optimising. Keep the next task and its evidence in TODO.md.

[manual]: https://publib.boulder.ibm.com/epubs/pdf/7897b.pdf
