# Highlander ISAM

These rules supplement [Highlander's rules](../AGENTS.md) for `isam/`.
Read [MANIFEST.md](MANIFEST.md) and [TODO.md](TODO.md) first.
Work on one task at a time. Keep its ID in the change description.

## Extract the specification

- Use the C-ISAM 7.2 Programmer's Manual. Look for `7.2.pdf` in this
  directory, then elsewhere in the repository. The manifest links
  to the same edition. Verify the edition before extracting facts.
- Cite the printed page and the relevant call, figure or table.
  Check extracted tables against the rendered page. Preserve units,
  conditional fields, repeated groups and symbolic offsets.
- Mark unknowns explicitly. If sources disagree, record both readings
  and their locations. Continue with the parts that are clear.
- Keep the original layout in `CISAM-7.2-FORMAT.md`, observable rules
  in `REQUIREMENTS.md` and Highlander design decisions in `DESIGN.md`.
  Preserve the original rule when documenting a deviation.
- Variable-length records are a requirement. A separate `.var` file
  is a design proposal. Apply this distinction throughout.
- During extraction, produce documentation and test cases in prose.
  Leave implementation and unresolved design choices for review.

## Protect the data

- Get maintainer approval before changing an on-disk format or
  settling an open architectural question. Explain the impact on
  existing data, recovery and compatibility.
- Document each persistent structure's byte layout and invariants.
  Provide a read-only consistency check and tests that corrupt a
  disposable copy. Keep repair separate from checking.
- Validate bytes read from disk before using them. Report corruption
  and I/O failures in release builds. Use side-effect-free assertions
  for programmer preconditions, postconditions and internal invariants.
- Route storage I/O through `io_ops`. Make each operation fail on
  demand in tests. Exercise short reads, short writes and sync errors.
- For changes to commit or recovery, interrupt writes at each relevant
  boundary. Reopen and recover twice. Check records, indexes and free
  space together. Verify that acknowledged commits survive and that
  no partial transaction becomes visible.

## Make small, testable changes

- Do not implement anything that cannot be tested. Identify the
  requirement and expected result. Write a failing test first and
  verify why it fails. Then make the smallest change that passes.
- Follow the existing `CHECK_*` convention. Run the affected tests
  and inspect their output. Report what ran, what failed and what
  remains untested. Keep task IDs stable when updating TODO.md.
- Stay within the agreed scope. Justify added complexity. Support
  performance claims with reproducible measurements under equivalent
  durability settings.
