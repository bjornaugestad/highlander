# Highlander ISAM Design

This file records Highlander-specific decisions. C-ISAM behavior belongs
in `REQUIREMENTS.md`; original C-ISAM disk layouts belong in
`CISAM-7.2-FORMAT.md`.

## ISAM-03: Fixed-width integer types

**Decision:** Use fixed-width integer types from `<stdint.h>` instead of
plain `int` for integer values in the public API and persistent formats.
Choose the width and signedness for each value according to its range and
meaning. Do not rely on implementation-defined `int` width, compiler
padding, or native structure layout for serialized data.

**Reason:** The modern Highlander version needs explicit, portable integer
representations. C-ISAM's field widths remain source facts and do not by
themselves determine Highlander's API or disk format.

**Still to decide:** Widths and signedness for each API and format field;
byte order and versioning for persistent values; conversion and range
checks at API and disk boundaries. These choices must be documented with
the relevant contracts before implementation.

## ISAM-03: Abstract data types

**Decision:** Design the library around abstract data types with explicit
operations and invariants. Keep representation details private behind
their interfaces, and make ownership and lifetime rules explicit.

**Reason:** Encapsulation lets each component maintain its invariants and
be tested through its supported operations. It also keeps callers from
depending on in-memory representations that may change.

**Still to decide:** The ADT boundaries, operation contracts, error
behavior, and ownership rules. Define these alongside the requirements and
test cases before implementation.

## ISAM-03: Testing depth

**Decision:** Apply very thorough testing throughout development. Each
observable requirement and internal invariant should have focused tests.
Exercise boundary cases, invalid and corrupt input, resource failures,
short I/O, and recovery paths where applicable. Use deterministic fault
injection for storage and transaction failure points.

**Reason:** Correctness includes behavior under failure and across
reopen/recovery, not only successful calls in a single process.

**Still to decide:** Per-component coverage targets and the exact test
matrix. Keep tests within Highlander's embedded `CHECK_*` convention,
inspect test output, and run the affected checks sequentially.

## ISAM-03: Correctness before performance

**Decision:** Prioritize correctness over performance during the current
design and implementation work. Establish behavior, invariants, failure
handling, and recovery correctness before considering optimization.

**Reason:** The first goal is a dependable library with well-defined
behavior. Performance is not currently a requirement or a reason to add
complexity.

**Still to decide:** Revisit performance requirements only when correctness
is established and concrete workloads or measurements make the tradeoffs
clear.

## ISAM-03: Function result and errno contract

**Decision:** Every public function returns `ISAM_SUCCESS` or
`ISAM_FAILURE`. On failure it sets the C library `errno` to describe the
failure. Success does not promise to clear `errno`. Return values use a
fixed-width integer type; they do not encode individual error conditions.

**Source and compatibility:** C-ISAM functions return a nonnegative value
on success and a negative value on failure, with the reason stored in
`iserrno` (C-ISAM Programmer's Manual 1-19). Appendix C defines C-ISAM
error names and values, including `EBADARG` 102, `EENDFILE` 110, and
`ENOREC` 111 (C-5 to C-6). Highlander has no promised C-ISAM API/ABI
compatibility (MANIFEST.md, “Purpose” and “How to use the reference”), so
this is an intentional API adaptation. The manual does not require using
the process C `errno` variable.

**Still to decide:** Map each failure condition to an appropriate
`errno` value, including corruption, duplicate keys, end-of-range, and
resource failures. Record those mappings in `REQUIREMENTS.md` before
implementation. Do not reuse C-ISAM numeric error values as `errno` values.

## ISAM-03: Positional byte I/O

**Decision:** Introduce an internal `struct isam_io_ops` interface
with a borrowed context and read/write callbacks. Backend-local
descriptors are int, runtime offsets are off_t, and buffer lengths
and transfer counts are size_t. Require eight-bit bytes and at least
64-bit off_t using compile-time assertions. Do not change the ABI with
_FILE_OFFSET_BITS. Persistent offsets use explicitly encoded
fixed-width integers, validated before conversion to off_t.

The descriptor (fd) is an opaque backend-local token valid only
while the file is open. Reserve file_id for persistent file identities.

Each transfer callback attempts one nonzero-length positional
transfer of at most SSIZE_MAX bytes and returns success or failure.
Success reports the actual byte count,
including a short transfer or zero. Failure preserves the errno
supplied by the callback; the dispatch functions leave the caller's
transfer count unchanged. Failure makes no promise about the state
of the destination buffer or the file, except that EINTR means no
bytes were transferred by that attempt.

Read/write dispatchers do not retry EINTR, loop over short
transfers, buffer data, synchronize storage or acquire locks.
Exact transfers and their retry policy are separate operations above
this primitive. This keeps the backend replaceable by memory,
fault-injection and transaction implementations.

**Decision:** Open and close are also callbacks. Open existing files
without creation or truncation. Create new files exclusively. Open
failure leaves the output descriptor unchanged. Close consumes it,
including on failure; do not retry close on the Linux target.

The stateless POSIX backend uses the nonnegative descriptor as its
backend-local token, without a separate table. It opens read/write
with O_CLOEXEC and creates files with mode 0600 subject to umask.
Descriptors may be reused after close. Higher layers must not
interpret the token or serialize it as a persistent identity.

**Decision:** The POSIX backend maps positional reads and writes to
pread and pwrite. Get size uses fstat and reports a nonnegative off_t.
Sync uses fsync. Each operation attempts the system call once and
propagates errno. Sync covers the open file, not its parent directory
or a multi-file transaction.

**Decision:** Exact read and write operations preflight the end
offset for overflow (EOVERFLOW), retry EINTR, and advance buffer and
offset after short transfers. An unexpected EOF or successful
zero-byte write returns EIO, preventing a zero-progress loop.
Other errors propagate without retry. A failed exact transfer can
have transferred a prefix; no rollback or durability is promised.

**Still to decide:** Durable file identities.
Extend the interface as each operation is implemented and tested.

## ISAM-03: Text collation

**Decision:** Plan for a separate text key type and a configurable
comparison callback, independent of the storage I/O backend.
A composite key may use different comparison rules per key part.

Persistent index metadata must identify the collation rule and,
where applicable, its version. Never persist a callback address.
Resolve the rule to a function and context when opening an index.
A changed ordering rule may require rebuilding the index; do not
silently use an incompatible comparator on an existing tree.

**Still to decide:** The callback signature, registration API,
collation identifiers, versioning and compatibility checks.
Implement and test these when key comparison is introduced.
