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
