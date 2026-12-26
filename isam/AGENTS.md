# Highlander ISAM

These rules supplement [Highlander's rules](../AGENTS.md) for `isam/`.
Read [MANIFEST.md](MANIFEST.md), [TODO.md](TODO.md) and the relevant
sections of [DESIGN.md](DESIGN.md) first. Verify the checkout and read
the actual code and tests before assuming prior work is present.
Work on one task at a time. Keep its ID in the change description.

ISAM is temporarily a standalone C/POSIX library. Do not introduce
Highlander or Meta build dependencies. Keep the local status definitions
until integration is addressed explicitly.

## Manual-first development

For each new feature or storage algorithm, follow these steps in order:

1. Extract the relevant C-ISAM 7.2 behavior and storage algorithm.
   Cite the manual and record any unspecified details.
2. Understand the likely rationale. Label hypotheses as such; do not
   attribute undocumented motives to the original developers.
3. Identify historical constraints that still apply and requirements
   specific to Highlander.
4. Choose the smallest suitable design. Document and justify departures
   from C-ISAM before implementation; obtain maintainer approval.
5. Specify observable acceptance tests and write failing tests before
   implementation.
6. Implement the agreed behavior, run the tests and inspect the results.

Use C-ISAM as the starting point, not as a binary compatibility target.
Established algorithms are preferred over novel designs without a
demonstrated need. Do not invent missing details in the manual.

Every new feature must satisfy an accepted requirement in
REQUIREMENTS.md. Extract and approve the relevant requirements
incrementally before coding; do not wait for the entire manual to
be transcribed. New requirements need maintainer approval. Features
outside the accepted scope belong in the backlog, not in the patch.

Keep file-format facts, reasoning, decisions and test evidence
separate. An accepted design is not an implemented feature. Do not
introduce speculative abstractions, optimization or compatibility
layers merely because the manual describes an optional facility.

## Extract the specification

- Use the C-ISAM 7.2 Programmer's Manual. Look for `isam-7.2.pdf` or `7.2.pdf` in this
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

## Programming contracts and assertions

- Die early. Use `assert()` extensively to detect programming errors
  as close to their origin as possible.
- Assert all applicable function argument preconditions, including
  non-NULL pointers, valid lengths, ranges, enum values and required
  object state. This applies to public, internal and static functions.
- Place argument assertions at the beginning of the function, before
  using the arguments. Assert relationships between arguments too.
- Do not replace assertions with defensive error returns for caller
  contract violations. Handle operational failures using the error
  propagation rules below.
- Assert internal invariants and postconditions wherever practical.
- Use _Static_assert() for compile-time invariants and platform
  requirements. Reject unsupported builds instead of silently
  changing the platform ABI to accommodate them.
- Assertions must have no side effects. Never put required work or
  runtime error handling inside an assertion.
- Validate external input and persistent data in all builds. Invalid
  disk data, I/O failures and resource exhaustion must be handled
  even when `NDEBUG` is defined.
- Test debug and release builds. Test checks must remain active with
  `NDEBUG` defined.

## C style and error propagation

- Always leave a blank line after a block of assertions.
- Always leave a blank line after an if statement, including unbraced
  statements, before the next statement. Keep else branches attached.
- Preserve errno when propagating errors from POSIX functions that
  already set it. Return failure or NULL directly as appropriate.
  Use fail(error_code) when establishing an error cause ourselves.
- Prefer calloc() when an object needs zero initialization. Use
  malloc() when all relevant members are initialized explicitly.
- Use memset() rather than hand-written loops for bytewise filling
  or clearing. Do not clear memory already initialized by calloc().
  On supported targets, an all-zero pointer representation is NULL.
- Prefer standard library functions to hand-written string or buffer
  manipulation. On our GNU/Linux target, asprintf() is acceptable.
- Use one named struct per type; do not add typedef aliases for ADTs.
  The existing status_t is a Highlander compatibility exception.
- Use size_t for array subscripts, loop counters over arrays, sizes
  and element counts. Use fixed-width integers for identifiers and
  fields requiring an explicit width. Narrow only when the value
  is known to fit.
- Avoid casts. Prefer correcting the underlying types. Use explicit
  casts only when necessary and when the conversion is known to be
  valid.
- Use int fd for file descriptors and backend-local file handles,
  FILE *fp for streams, and file_id for persistent file identities.

## ADT lifecycle

- Name the primary object argument of ADT functions `p`. Use
  descriptive names for the remaining arguments.
- Name allocating constructors `foo_new()`. Return an initialized
  object pointer, or NULL with errno set on failure.
- Pass mandatory initialization values as constructor arguments.
  Avoid introducing incomplete object states that require immediate
  setter calls after construction.
- Name destructors `foo_free()`. Return void. Assert valid arguments
  and required object state.
- Keep object allocation separate from resource acquisition. Use
  `foo_open()` and `foo_close()` for resource lifetime where needed.
  Opening borrows an existing closed object; closing does not free it.
- Failed open leaves the object closed and reusable. Assert illegal
  lifecycle transitions. Free resource-owning objects only when closed.
- Tests must use valid function arguments and exercise operational
  failures. Do not deliberately trigger argument assertions.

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

## Patch workflow and session handoff

- Work on one numbered patch at a time. The user applies, reviews,
  tests, commits and pushes. Never commit or push to the user's
  repository on your own. Use a scratch baseline to produce and
  validate a git-apply patch against the agreed checkout.
- Assume the user's current directory is isam/. Supply an apply
  check, apply, diff check and test commands grouped in parentheses
  with "|& tee x". Leave the clipboard untouched. Supply a
  separate git add/commit/push command with the patch number.
- Keep routine checks quiet on success. Preserve diagnostics and
  failure status. Let make -k continue with independent tests.
  Use pipefail when piping make output through tee.
- Respect the caller's MAKEFLAGS. Leave job counts to the user.
  Keep Valgrind out of toolcheck and fullcheck. Leave make valgrind
  for the user to run locally when needed.
- Supply make toolcheck for routine verification with one toolchain
  (GCC by default). Use make check for a quick debug run and make
  fullcheck for the optional GCC and Clang matrix. Report unavailable
  compilers and sanitizers rather than claiming they were run.
- Keep MANIFEST.md as the entry point, TODO.md as the work plan, and
  DESIGN.md as the decision record. Distinguish pending design,
  accepted contracts, working code and actually executed tests.
  Do not reimplement completed patches on a new chat or infer
  requirements from the presence of a public API stub.
