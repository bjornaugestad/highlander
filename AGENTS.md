# Highlander

Highlander is a long-lived C project. Simplicity, correctness,
performance and maintainability are primary design goals.

## General principles

- Keep it simple.
- Prefer readable C over clever abstractions.
- Respect existing design decisions and coding conventions.
- Do not introduce external dependencies without approval.
- Do not modernize working code merely because it is old.
- Read existing comments before proposing changes.
- Understand the rationale behind existing implementations.
- Assertions are intentional. Programming errors should fail early.

## Code review

- Prioritize actual bugs over theoretical problems.
- Examine callers before suggesting changes to an API.
- Read both the implementation and the corresponding header.
- Distinguish bugs from intentional design decisions.
- Distinguish documented behaviour from actual behaviour.
- Avoid speculative findings without supporting evidence.
- Do not report integer wraparound issues unless explicitly requested.
- Ignore archived_code directories.
- Ignore html_*.c unless explicitly requested.
- Do not repeat issues already documented in TODO comments.
- Do not modify source code during a review.

## Review output

- Write feedback in English.
- Produce one downloadable Markdown file.
- Hard-wrap prose at column 72.
- Group findings by source file.
- Sort findings by descending line number within each file.
- Omit files without findings.
- Use cscope-compatible references:

      filename function_name line_number

- Explain the problem and suggest a minimal correction.
- State assumptions and uncertainties explicitly.
- Avoid generic praise and unnecessary summaries.

## Build system

- Read Makefile and makefile.actual before building or testing.
- Do not introduce CMake, Meson or Autotools.
- The project uses GNU C17 with strict compiler warnings.
- Compiler warnings are treated as errors.
- Debug, release and sanitizer builds are supported.

Build commands:

    make debug
    make release
    make san
    make check

## Testing

- Tests are generally embedded in the source files.
- Test code is enabled through CHECK_* preprocessor definitions.
- Read existing tests before adding new ones.
- Run tests sequentially to avoid port number conflicts.
- Inspect test output rather than relying solely on make exit status.
- Understand the existing test execution model before criticizing it.
- Do not introduce external testing frameworks.
- Do not claim that tests pass unless they were actually executed.

## Changes

- Never change source code, just make suggestions
- Make the smallest change that solves the actual problem.
- Preserve API compatibility unless otherwise requested.
- Avoid unrelated refactoring.
- Provide patches compatible with git apply when requested.
- Do not commit or push changes without explicit approval.

## Dead code analysis

Highlander is a library, not a standalone application.
Public API functions may be used by external applications.
Absence of callers within the repository does not imply
dead code. Preserve public API wrappers unless explicitly
asked to review the API itself.

## Asserts
- Assert all argument preconditions at function entry.
- This applies to public functions, static functions and wrappers.
- Validate untrusted data at the input boundary.
- Once validated, data is subject to internal precondition assertions.
- Assertions detect programming errors, not operational failures.
- Do not replace assertions with defensive runtime checks for
  conditions that indicate programming errors.
- Never put side effects inside assertions.
