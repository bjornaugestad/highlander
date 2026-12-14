# Highlander TODO

Last reconciled: 2026-12-14
Repository: bjornaugestad/highlander, master
Current tree: 727faddba82204392192d15ab3db29e30be49583
Codex review baseline: d28c1965cd7c5dc4a8866bdbb0218fcc2f2d6514

This is the canonical root-level maintenance and review backlog. It
supersedes the historical root TODO and todo.md. The Beep feature
roadmap remains in beep/TODO.md; consult beep/DESIGN.md and
beep/schema.md for Beep contracts. Keep the original Codex IDs here,
including Beep review findings, so the two lists do not duplicate
individual issues. AGENTS.md governs all changes.

## Instructions for maintainers and agents

- Read AGENTS.md and the relevant implementation, header and callers.
- Read Makefile and makefile.actual before building. Makefile is the
  active unified build; makefile.actual is a legacy reference.
- Work on one coherent task at a time. Preserve working API contracts,
  native database formats and existing data. Avoid unrelated changes.
- Deliver small patches suitable for git apply; no commit or push
  without explicit approval. Run relevant tests and report what ran.
- Use assertions for programming preconditions, not unchecked external
  input. Preserve status_t and errno contracts. Follow project style.
- Do not renumber or delete IDs. Update status, source location and
  evidence as work proceeds. Closed items remain for traceability.
- A successful build, a source inspection and a passing runtime test
  are different kinds of evidence. Never claim one proves the others.

## Current work and priorities

The maintainer reports successful builds and check-beep runs through
PostVote and CommentVote (patches 20a and 20b). The first 20c run
failed during shutdown with active Vote transactions. 20d enables
BDB deadlock detection; 20e addresses C-P0.003. Both need runtime
verification before 20c can be considered complete.
Follow beep/TODO.md for remaining milestones. Do not start beepd
before database qualification.

For Highlander maintenance, the suggested order is:

1. Finish reproducible build and integration fixtures (C-P1.006).
2. Address shared connection/serialization contracts needed by Beep.
3. Resolve process/TCP/BDB lifecycle ordering and failure cleanup.
4. Review the remaining P0 correctness findings, then P1/P2 items.
5. Resolve API/design decisions separately and measure optimizations.
6. Re-run a complete independent review after the changes, and
   reconcile new results against these IDs rather than duplicating
   the backlog. Keep the earlier review as historical evidence.

The sequence is a work plan, not a new severity assessment. Fix
blocking correctness issues before relying on affected functionality.

## Status and source evidence

- OPEN: outstanding report finding; revalidate before editing.
- PARTIAL: some aspects have been addressed, further work remains.
- DECISION: a policy, lifetime or API contract must be decided first.
- ADDRESSED: the reported defect is addressed in the current active
  source path; checked off for planning, not a claim of full testing.
- DONE: reserved for explicitly verified completion with evidence.
  Record tests and revision before upgrading ADDRESSED to DONE.
- Historical-only labels MERGED, SUPERSEDED and DONE-HISTORICAL
  preserve the original disposition; REVIEW and QUALIFY remain open.

All 105 original findings are retained (101 reported confirmed, four
suspected). Original priority labels P0/P1/P2/P3 are editorial and not
Codex severity ratings. Original report locations below refer to the
review baseline, not necessarily today's line numbers. Where files
are byte-identical between trees the locations are still applicable;
otherwise locate the function in current source before making changes.
Current line numbers are noted selectively where checked.

Most Meta and HTTP source files cited by Codex have identical Git blob
IDs in the two trees. Changed files include connection.c,
http_server.c, the active Makefile, and several Beep implementation
and header files. Unchanged findings are carried forward, not claimed
as independently reproduced. Changed findings were reconciled using
current source and known maintainer results. No new build, runtime
suite, or complete independent review was performed for this document.

The original Codex report's 51 configured test invocations required
local fixtures and a release linker override; some HTTP-labelled
checks were actually TCP checks. UBSan diagnostics and installed-header
build failures were also reported. Those results are not a clean bill
of health for the present tree.

Maintainer-reported evidence: the unified Makefile builds debug,
release and sanitizer variants; make check was reported successful;
make check-beep was reported successful through CommentVote (20b).
Integration fixtures are still outstanding. Graceful restart tests do
not prove crash or power-loss durability. The normal check-beep entry
point selects debug; other configurations need separate runtime checks.

### Codex backlog status

| Status | Count |
|---|---:|
| OPEN | 78 |
| PARTIAL | 2 |
| DECISION | 5 |
| ADDRESSED | 20 |
| Total | 105 |

The historical tasks in the final section are separate from these
105 findings. Cross-references identify overlap; do not create a
second fix for the same issue.

## Build

### Makefile

- [x] C-P1.001 ADDRESSED - Parallel goals can write the same build twice
  Makefile install 70
  Codex: confirmed.
  Active Makefile uses one recursive build per configuration and
  serializes the configuration goals.

- [x] C-P1.002 ADDRESSED - Release checks use different flags
  Makefile check 63
  Codex: confirmed.
  All checks use the same per-configuration compiler and mode flags as
  production objects.

- [x] C-P1.003 ADDRESSED - Failed clean commands report success
  Makefile gcc_clean 55
  Codex: confirmed.
  Active clean recipes propagate rm failure; destructive goals cannot be
  combined with builds.

- [x] C-P1.004 ADDRESSED - Default PIE linking rejects release objects
  Makefile gcc_release 49
  Codex: confirmed.
  Release compilation and linking use matched non-PIE defaults. Recheck
  alternative toolchains.

- [x] C-P1.005 ADDRESSED - Build and check can select different
  compilers
  Makefile gcc_debug 43
  Codex: confirmed.
  The same CC and TOOLCHAIN selection reaches the recursive build and
  checks.

### makefile.actual

- [ ] C-P3.001 DECISION - Standalone install requires prior Meta
  installation
  makefile.actual install-highlander 338
  Codex: suspected.
  Separate install-meta and install-highlander targets are intentional.
  The latter requires installed Meta for downstream consumers. Document
  that prerequisite; do not make installation inseparable.

- [ ] C-P1.006 PARTIAL - The suite assumes an unprovided local test
  setup
  makefile.actual check 308
  Codex: confirmed.
  The active Makefile generates the configfile fixture and separates
  integration tests. check-beep has a disposable database runner.
  TCP/TLS and HTTP integration still need self-contained local fixtures;
  no external service should be required for a routine test.

- [x] C-P1.007 ADDRESSED - Removed objects can remain in the archive
  makefile.actual libchopped.a 297
  Codex: confirmed.
  Active Makefile removes archives before recreating them and tracks its
  source definitions.

- [x] C-P1.008 ADDRESSED - Build option changes leave stale objects
  makefile.actual objects 288
  Codex: confirmed.
  Per-configuration .flags stamps record effective compiler, flags and
  libraries; build rules also depend on Makefile. Verify with a
  configuration-change regression.

- [x] C-P1.009 ADDRESSED - Most checks miss header changes
  makefile.actual tcp_server_check 276
  Codex: confirmed.
  Both production and check translation units generate and include
  dependency files (-MMD -MP).

- [x] C-P1.010 ADDRESSED - Test programs lack an output directory
  prerequisite
  makefile.actual array_check 233
  Codex: confirmed.
  Object, test and application rules create their output directories
  before use.

- [x] C-P1.011 ADDRESSED - The HTTP targets run the wrong programs
  makefile.actual http_client_check 231
  Codex: confirmed.
  The active integration targets compile the actual HTTP server and
  client CHECK entry points. Full fixture-independent execution remains
  tracked by C-P1.006.

## meta

### meta/src/connection.c

- [ ] C-P0.008 OPEN - Readiness ignores prefetched bytes
  meta/src/connection.c data_on_socket 526
  Codex: confirmed.
  Current connection.c still checks socket readiness directly. Reconcile
  the public readiness contract with buffered input. Current:
  data_on_socket (528).

- [ ] C-P0.009 OPEN - Integer decoders require one complete read
  meta/src/connection.c connection_read_u64 448
  Codex: confirmed.
  The zero-length change did not change short-read semantics. Review
  exact-length typed decoding without changing the general
  connection_read contract accidentally. Current: connection_read_u64
  (452).

- [ ] C-P1.031 OPEN - A new connection can inherit old buffered bytes
  meta/src/connection.c connection_close 271
  Codex: confirmed.
  The close/recycle lifetime contract still requires verification of
  buffer reset between connections. The recent zero-length change does
  not address this. Current: connection_close (265).

### meta/src/connection.h

- [ ] C-P2.005 OPEN - Three declared connection accessors cannot link
  meta/src/connection.h connection_get_fd 129
  Codex: confirmed.

### meta/src/gensocket.c

- [ ] C-P1.028 OPEN - A TLS read can time out with plaintext ready
  meta/src/gensocket.c ssl_read 635
  Codex: confirmed.

- [ ] C-P1.029 OPEN - Shutdown can wait forever for a handshake
  meta/src/gensocket.c ssl_accept 467
  Codex: confirmed.

- [ ] C-P1.030 OPEN - A failed bind retains the descriptor
  meta/src/gensocket.c socket_create_server_socket 267
  Codex: confirmed.

### meta/src/gensocket.h

- [ ] C-P2.006 OPEN - The socket type getter has no definition
  meta/src/gensocket.h socket_get_type 26
  Codex: confirmed.

### meta/src/meta_configfile.c

- [ ] C-P1.034 OPEN - Oversized settings silently change value
  meta/src/meta_configfile.c get_name_and_value 109
  Codex: confirmed.

### meta/src/meta_list.c

- [ ] C-P1.033 OPEN - Partial merges lose ownership on allocation
  failure
  meta/src/meta_list.c list_merge 282
  Codex: confirmed.

### meta/src/meta_process.c

- [ ] C-P2.002 OPEN - Service exit codes never reach
  process_get_exitcode
  meta/src/meta_process.c process_wait_for_shutdown 552
  Codex: confirmed.
  Preserve the joined service result and verify process_get_exitcode.

- [ ] C-P1.019 OPEN - Startup failure triggers two independent teardown
  paths
  meta/src/meta_process.c process_start 497
  Codex: confirmed.
  Review ownership of startup rollback against the existing do/undo
  contract; do not make cleanup idempotent by default.

- [ ] C-P0.007 OPEN - Service setup can start threads before SIGTERM is
  blocked
  meta/src/meta_process.c process_start 482
  Codex: confirmed.
  Install the signal handling contract before any service creates
  workers.

- [ ] C-P1.020 OPEN - Valid empty account fields cause process
  termination
  meta/src/meta_process.c get_uid_from_etc_passwd 445
  Codex: confirmed.

- [ ] C-P1.021 OPEN - Each nonmatching account leaks its split fields
  meta/src/meta_process.c get_uid_from_etc_passwd 444
  Codex: confirmed.

- [ ] C-P1.022 OPEN - Partial launch repeats shutdown and misses undo
  meta/src/meta_process.c process_start_services 402
  Codex: confirmed.
  Define the cleanup sequence for a partially launched set of services.

- [ ] C-P1.023 OPEN - Service shutdown failures are discarded
  meta/src/meta_process.c shutdown_thread 276
  Codex: confirmed.

### meta/src/meta_seccomp.h

- [ ] C-P1.032 OPEN - The release contract contradicts the active
  implementation
  meta/src/meta_seccomp.h meta_release_perms 13
  Codex: confirmed.
  The permission-drop implementation is intentionally inactive. Resolve
  the header/release contract for the no-op state. Do not enable the old
  filter merely to resolve the finding; deployment policy is a separate
  decision (H-009).

### meta/src/tcp_client.c

- [ ] C-P2.003 OPEN - Buffer size settings never resize the buffers
  meta/src/tcp_client.c tcp_client_set_writebuf_size 325
  Codex: confirmed.

- [ ] C-P2.004 OPEN - Timeout and retry settings never reach I/O
  meta/src/tcp_client.c tcp_client_set_retries_write 221
  Codex: confirmed.

### meta/src/tcp_client.h

- [ ] C-P2.007 OPEN - Endpoint setters are declared without definitions
  meta/src/tcp_client.h tcp_client_set_port 24
  Codex: confirmed.

### meta/src/tcp_server.c

- [ ] C-P1.026 OPEN - Releasing root resources leaves a stale TLS
  context
  meta/src/tcp_server.c destroy_server_ctx 532
  Codex: confirmed.

- [ ] C-P1.027 OPEN - Buffer allocation failure leaks buffers
  meta/src/tcp_server.c tcp_server_init 299
  Codex: confirmed.

### meta/src/tcp_server.h

- [ ] C-P2.008 OPEN - The advertised socket selector cannot link
  meta/src/tcp_server.h tcp_server_set_unix_socket 55
  Codex: confirmed.

### meta/src/threadpool.c

- [ ] C-P3.004 DECISION - Waking producers does not establish their
  completion
  meta/src/threadpool.c threadpool_destroy 403
  Codex: suspected.
  Define whether submission can overlap destruction. Keep the existing
  simple lifetime contract if appropriate, then document and test it.

- [ ] C-P1.024 OPEN - Both finish modes drain queued work
  meta/src/threadpool.c threadpool_destroy 386
  Codex: confirmed.

- [ ] C-P1.025 OPEN - Idle workers spin while another worker runs
  meta/src/threadpool.c threadpool_exec_thread 121
  Codex: confirmed.

## http

### http/src/cookies.c

- [ ] C-P1.067 OPEN - Multiple unversioned cookies become one value
  http/src/cookies.c parse_old_cookie 458
  Codex: confirmed.

- [ ] C-P1.068 OPEN - Failed numeric conversion leaks a string
  http/src/cookies.c parse_new_cookie_secure 383
  Codex: confirmed.

- [ ] C-P1.069 OPEN - Versioned cookie slices include delimiters
  http/src/cookies.c parse_new_cookie_name 354
  Codex: confirmed.

- [ ] C-P1.070 OPEN - A failed setter is reported as success
  http/src/cookies.c parse_cookie_attr 260
  Codex: confirmed.

### http/src/entity_header.c

- [ ] C-P1.065 OPEN - Content-MD5 is assigned to Allow
  http/src/entity_header.c parse_content_md5 503
  Codex: confirmed.

- [ ] C-P1.066 OPEN - The content type predicate sees recycled state
  http/src/entity_header.c entity_header_content_type_is 229
  Codex: confirmed.

### http/src/general_header.c

- [ ] C-P1.062 OPEN - Multiple cache directives lose their first member
  http/src/general_header.c parse_cache_control 1012
  Codex: confirmed.

- [ ] C-P1.063 OPEN - Most cache directives lack a final CRLF
  http/src/general_header.c send_cachecontrol 815
  Codex: confirmed.

- [ ] C-P1.064 OPEN - only-if-cached is never serialized
  http/src/general_header.c cachecontrol_field_set 688
  Codex: confirmed.

### http/src/highlander.c

- [ ] C-P0.011 OPEN - Closing paths discard buffered responses
  http/src/highlander.c serviceConnection2 293
  Codex: confirmed.

- [ ] C-P1.035 OPEN - HEAD sends the entity
  http/src/highlander.c serviceConnection2 267
  Codex: confirmed.

### http/src/http_client.c

- [ ] C-P0.010 OPEN - The second GET reuses live message state
  http/src/http_client.c http_client_get 74
  Codex: confirmed.

### http/src/http_client.h

- [ ] C-P2.013 OPEN - The advertised POST entry point does not link
  http/src/http_client.h http_client_post 22
  Codex: confirmed.

### http/src/http_cookie.h

- [ ] C-P2.012 OPEN - Installed headers rely on include order
  http/src/http_cookie.h cookie_dump 20
  Codex: confirmed.

### http/src/http_request.h

- [ ] C-P2.014 OPEN - Nine request setters lack definitions
  http/src/http_request.h request_set_www_authenticate 163
  Codex: confirmed.

- [ ] C-P2.015 OPEN - Both content type helpers lack definitions
  http/src/http_request.h request_get_content_type 90
  Codex: confirmed.

### http/src/http_response.h

- [ ] C-P2.016 OPEN - The declared cache-control string setter is absent
  http/src/http_response.h response_set_cache_control 44
  Codex: confirmed.

### http/src/http_server.c

- [x] C-P2.009 ADDRESSED - The latency check measures process CPU time
  http/src/http_server.c check_response_time 1229
  Codex: confirmed.
  Current check_response_time uses CLOCK_MONOTONIC and elapsed wall
  time. Maintainer previously reported the integration-test changes
  applied; full integration run remains outstanding.

- [x] C-P1.036 ADDRESSED - A wrong body still passes the server test
  http/src/http_server.c make_request 1209
  Codex: confirmed.
  Current make_request exits with EXIT_FAILURE on a response-body
  mismatch.

- [x] C-P1.037 ADDRESSED - The real server test fails to compile
  http/src/http_server.c make_request 1196
  Codex: confirmed.
  The actual HTTP server test entry point is in the active Makefile;
  make_request now uses the corrected client API. Re-run the integration
  suite with local fixtures.

- [ ] C-P2.010 OPEN - Explicit zero retries are ignored
  http/src/http_server.c http_server_configure 1016
  Codex: confirmed.
  The recent HTTP server changes were in the test area; the reported
  production-code area still needs resolution. Recheck the named
  function before editing.

- [ ] C-P1.038 OPEN - Logging errors leave a closed stream installed
  http/src/http_server.c http_server_add_logentry 842
  Codex: confirmed.
  The recent HTTP server changes were in the test area; the reported
  production-code area still needs resolution. Recheck the named
  function before editing.

- [ ] C-P1.039 OPEN - Logging state races across workers
  http/src/http_server.c http_server_add_logentry 769
  Codex: confirmed.
  The recent HTTP server changes were in the test area; the reported
  production-code area still needs resolution. Recheck the named
  function before editing.

- [ ] C-P2.011 OPEN - Two rotations within one second overwrite a log
  http/src/http_server.c rotate_if_needed 721
  Codex: confirmed.
  The recent HTTP server changes were in the test area; the reported
  production-code area still needs resolution. Recheck the named
  function before editing.

- [ ] C-P1.040 OPEN - The log mutex is destroyed before workers finish
  http/src/http_server.c http_server_free 253
  Codex: confirmed.
  The recent HTTP server changes were in the test area; the reported
  production-code area still needs resolution. Recheck the named
  function before editing.

- [ ] C-P1.041 OPEN - Pool allocation failure leaves a dangling pages
  pointer
  http/src/http_server.c http_server_free_page_structs 231
  Codex: confirmed.
  The recent HTTP server changes were in the test area; the reported
  production-code area still needs resolution. Recheck the named
  function before editing.

### http/src/request.c

- [ ] C-P1.055 OPEN - Connection directives never update persistence
  http/src/request.c parse_request_headerfield 2062
  Codex: confirmed.

- [ ] C-P1.056 OPEN - Empty query values are treated as decoding errors
  http/src/request.c decode_uri_param_value 1734
  Codex: confirmed.

- [ ] C-P1.057 OPEN - A split POST body is rejected
  http/src/request.c read_posted_content 1552
  Codex: confirmed.

- [ ] C-P1.058 OPEN - An attached POST entity is never sent
  http/src/request.c request_send 1529
  Codex: confirmed.

- [ ] C-P1.059 OPEN - Comma-separated options are joined without
  delimiters
  http/src/request.c req_parse_multivalued_fields 980
  Codex: confirmed.

- [ ] C-P1.060 OPEN - A form name can consume the next field
  http/src/request.c request_get_field_namelen 797
  Codex: confirmed.

- [ ] C-P1.061 OPEN - Media negotiation uses a substring test
  http/src/request.c request_accepts_media_type 674
  Codex: confirmed.

### http/src/response.c

- [ ] C-P0.012 OPEN - Short reads silently truncate successful responses
  http/src/response.c response_receive 1645
  Codex: confirmed.

- [ ] C-P1.042 OPEN - Redirects leave their bodies in the stream
  http/src/response.c response_receive 1612
  Codex: confirmed.

- [ ] C-P1.043 OPEN - Empty chunked entities fail and trailers remain
  unread
  http/src/response.c read_chunked_response 1582
  Codex: confirmed.

- [ ] C-P1.044 OPEN - A chunk length error leaks earlier chunks
  http/src/response.c read_chunked_response 1547
  Codex: confirmed.

- [ ] C-P1.045 OPEN - The failure return can leave the error unset
  http/src/response.c response_send 1117
  Codex: confirmed.

- [ ] C-P1.071 OPEN - Chunked output advertises two incompatible formats
  http/src/response.c response_send 1092
  Codex: confirmed.

- [ ] C-P1.046 OPEN - File read errors are reported as success
  http/src/response.c send_entire_file 1030
  Codex: confirmed.

- [ ] C-P1.047 OPEN - Changing ownership can free caller-owned data
  http/src/response.c response_set_content_buffer 960
  Codex: confirmed.

- [ ] C-P1.048 OPEN - Recycling loses an owned body
  http/src/response.c response_recycle 951
  Codex: confirmed.

- [ ] C-P1.049 OPEN - Chopped responses retain previous bodies
  http/src/response.c response_recycle 936
  Codex: confirmed.

- [ ] C-P1.050 OPEN - Failed cookie-list replacement breaks the pool
  http/src/response.c response_recycle 933
  Codex: confirmed.

- [ ] C-P1.051 OPEN - Disabled cookie attributes appear on the wire
  http/src/response.c create_cookie_string 450
  Codex: confirmed.

- [ ] C-P1.052 OPEN - The cookie value is serialized twice
  http/src/response.c create_cookie_string 434
  Codex: confirmed.

- [ ] C-P1.053 OPEN - Age runs into the next header
  http/src/response.c send_age 251
  Codex: confirmed.

- [ ] C-P1.054 OPEN - Chopped file responses lack path storage
  http/src/response.c response_new 204
  Codex: confirmed.

### http/src/rfc1738.c

- [ ] C-P1.072 OPEN - Encoding a slice can fail despite ample space
  http/src/rfc1738.c rfc1738_encode 121
  Codex: confirmed.

## beep

### beep/beepdbd/bdb_server.c

- [ ] C-P1.013 OPEN - Close errors cannot reach the caller
  beep/beepdbd/bdb_server.c bdb_server_shutdown_func 403
  Codex: confirmed.
  Current bdb_server_shutdown_func still returns success without
  propagating close results. Coordinate with C-P1.023. Current function
  starts at line 1124.

- [ ] C-P1.014 OPEN - Failed open leaves created database handles behind
  beep/beepdbd/bdb_server.c open_databases 264
  Codex: confirmed.
  Current open_databases still has incomplete failure-path ownership
  handling. Preserve separate create/open/associate phases and test
  cleanup. Current function starts at line 979.

- [ ] C-P1.015 OPEN - Sequence cleanup skips the failed and later
  handles
  beep/beepdbd/bdb_server.c open_sequences 180
  Codex: confirmed.
  Current open_sequences still needs complete failure-path cleanup
  across created handles. Respect the separate create/open phases.
  Current function starts at line 305.

- [ ] C-P3.002 DECISION - Two server objects would share mutable handles
  beep/beepdbd/bdb_server.c bdb_server_get_db 97
  Codex: suspected.
  Current database and sequence handles remain process-global. Decide
  and document the intended single-instance contract; avoid redesign
  without a requirement for multiple instances.

### beep/beepdbd/db_user.c

- [x] C-P0.001 ADDRESSED - A failed begin leads to rollback of a null
  transaction
  beep/beepdbd/db_user.c bdb_user_add 135
  Codex: confirmed.
  bdb_user_add checks transaction creation before acquiring transaction-
  owned resources or attempting rollback.

- [x] C-P0.002 ADDRESSED - Commit failure is reported as a successful
  insert
  beep/beepdbd/db_user.c bdb_user_add 130
  Codex: confirmed.
  bdb_user_add checks commit status before assigning the caller-visible
  ID. Failure injection at the commit boundary is still required during
  qualification.

- [x] C-P1.012 ADDRESSED - A failed insert leaves the caller's User
  marked as stored
  beep/beepdbd/db_user.c bdb_user_add 114
  Codex: confirmed.
  bdb_user_add inserts a local copy and only publishes the ID after
  successful commit. The User CLI/API tests cover rejected inserts.

### beep/beepdbd/main.c

- [ ] C-P0.003 OPEN - Database teardown precedes the last client
  callback
  beep/beepdbd/main.c main 157
  Codex: confirmed.
  On 2026-12-14, the first 20c run crashed in __db_refresh from
  close_databases while Vote workers still waited in BDB. Patch 20e
  closes request admission and drains admitted handlers before BDB
  teardown, and frees the TCP server before the BDB object. Native
  regression test supplied; maintainer runtime verification pending.
  Queue closure, socket wakeup and bounded shutdown remain separate
  Meta lifecycle tasks.

- [x] C-P0.004 ADDRESSED - Workers start before the signal mask is
  installed
  beep/beepdbd/main.c main 137
  Codex: confirmed.
  beepdbd main blocks SIGTERM before tcp_server_init creates workers.
  The general Meta process contract is still tracked by C-P0.007.

- [ ] C-P2.017 DECISION - The transport option has no effect
  beep/beepdbd/main.c main 125
  Codex: confirmed.
  Development daemon intentionally uses TCP, but the parsed transport
  option still does not select the transport. Decide and document the
  production transport contract before changing behavior.

- [x] C-P0.005 ADDRESSED - Failure and success have the same reply
  status
  beep/beepdbd/main.c user_add_handler 69
  Codex: confirmed.
  handlers_user.c now sends separate success/failure status codes;
  user_add validates the reply and assigned ID. User CLI/API tests
  exercise failed and successful operations.

### beep/common/beep_user.h

- [ ] C-P2.001 PARTIAL - Common declarations have no linkable client API
  beep/common/beep_user.h user_update 42
  Codex: confirmed.
  The real User client API is declared in beepdb_client.h and
  implemented. The legacy user_get declaration remains in beep_user.h.
  Audit its public contract before removing or implementing it.

### beep/common/cbuf.c

- [ ] C-P1.016 OPEN - The embedded serialization check cannot build
  beep/common/cbuf.c main 506
  Codex: confirmed.
  The old CBUF_CHECK block is still present and not wired into the
  active Makefile. Bring serialization regression coverage into the
  normal checks rather than relying solely on CRUD tests.

- [ ] C-P0.006 OPEN - TCP fragmentation breaks otherwise valid records
  beep/common/cbuf.c readbuf_blob 472
  Codex: confirmed.
  The connection change addresses zero-length I/O only; exact-length
  decoding still needs a defined contract and regression coverage.
  Coordinate with C-P0.009.

- [x] C-P1.017 ADDRESSED - Empty strings and blobs fail in assertion
  builds
  beep/common/cbuf.c readbuf_string 451
  Codex: confirmed.
  connection_read and connection_write now return early for count == 0.
  Maintainer CRUD tests exercise empty strings; explicit zero-length
  blob coverage remains to be verified.

- [ ] C-P3.003 DECISION - Floating point fields depend on host
  representation
  beep/common/cbuf.c writebuf_double 161
  Codex: suspected.
  Define wire portability requirements before changing floating-point
  encoding. This is separate from native BDB storage portability.

### beep/tests/bdb_client.c

- [x] C-P1.018 ADDRESSED - A server error exits the test successfully
  beep/tests/bdb_client.c main 84
  Codex: confirmed.
  The existing bdb_client test now calls die_perror on user_add failure
  and returns a failing status for close failure. It is not the main
  check-beep regression executable.

## Historical tasks (merged from root TODO)

Stable H-IDs cover the substantive items in the old notes, dated
2004-2025. Historical command snippets are not current instructions.
The original text remains available in Git history.

- [ ] H-001 DECISION - HTTP Digest Authentication (2008-01-25)
  Reassess the original snoopy requirement before implementing Digest.
  RFC 2617 has been superseded. No new protocol work without a current
  use case and a clear compatibility requirement.

- [x] H-002 MERGED - Cache-Control cleanup (2006-01-03)
  Canonical tasks: C-P1.062, C-P1.063 and C-P1.064 in general_header.c.
  This item is merged, not a claim that Cache-Control is fixed.

- [ ] H-003 DECISION - File-response mmap optimization (2005-12-23)
  Consider mmap in response.c:send_entire_file only after correctness
  fixes (C-P1.046) and representative profiling. Compare throughput,
  memory and behavior on ordinary files; avoid speculative tuning.

- [ ] H-004 DECISION - Remove meta_error? (2004-07-24)
  Assess existing users and public contracts before changing or removing
  the error ADT. Preserve status_t/errno conventions and compatibility.

- [ ] H-005 DECISION - Replace meta_pair? (2004-07-24)
  Compare the actual pair, meta_map and string-map use cases. Keep
  existing public types unless a concrete simplification justifies it.

- [x] H-006 SUPERSEDED - Old certificate-generation recipe (2020-07-07)
  The 2025-10-16 note says it was replaced by the echoserver script.
  Do not revive the obsolete crypto recipe. The remaining test-fixture
  requirement is tracked by C-P1.006. TLS policy belongs in H-007.

- [ ] H-007 REVIEW - TLS policy and local test fixtures (2025-10-16)
  The historical note states TLS 1.3 is the intended minimum. Verify
  the active client/server policy and maintain it deliberately. Use
  local ephemeral test certificates in the integration fixture task
  (C-P1.006); do not introduce a dependency on external services.

- [ ] H-008 DECISION - Reduced HTTP surface and Tor (2025-10-16)
  Define the required HTTP/Chopped feature set, privacy guarantees and
  deployment assumptions before removing functionality. Research the
  relevant Tor documentation when needed. Keep this separate from
  ordinary HTTP correctness fixes and do not assume hidden-service
  deployment provides application security automatically.

- [ ] H-009 DECISION - Process isolation policy (2025-10-22)
  The old notes propose seccomp, prctl and namespaces. The current
  Meta permission-drop function is intentionally a no-op. Define
  deployment policy and external supervision first. Do not enable an
  obsolete filter or add a new sandbox architecture without approval.
  See also C-P1.032 for the existing API contract.

- [ ] H-010 DECISION - Allocations in hot paths (2025-10-22)
  Profile before optimizing malloc/free. Preserve cstring's required
  growth behavior and use realistic workloads. Preallocation is a
  configuration choice where useful, not a mandatory redesign.

- [ ] H-011 QUALIFY - HTTP/Chopped (2025-10-22)
  The reduced library and choppedworld target exist in Makefile.
  Verify feature boundaries, supported build modes, response lifecycle
  and dependency footprint. See C-P1.049 and C-P1.054; do not rebuild
  Chopped from scratch.

- [ ] H-012 OPEN - Idle persistent connections (2025-11-01)
  Establish timeout and worker-lifetime contracts for idle clients.
  Test that workers return to service and that shutdown completes.
  Preserve bounded connection pools and intentional backpressure;
  coordinate with the TCP/process lifecycle and readiness tasks.

- [x] H-013 DONE-HISTORICAL - Merge TCP and SSL sockets (2025-10-18)
  Marked done in the original notes. Current gensocket API uses
  socket_t. Keep the single socket abstraction.

- [x] H-014 DONE-HISTORICAL - Replace atoi calls (2025-10-21)
  Marked done in the original notes; use meta_convert for new parsing.
  This is historical status, not a new whole-tree audit of atoi calls.

## Additional qualification tasks

These entries are repository-wide integration work, not new Codex
findings. Beep-specific functional, integrity, import/export, recovery
and performance tasks remain in beep/TODO.md.

- [ ] Q-001 - Regression matrix for the active build
  Verify clean and incremental builds, header and configuration change
  tracking, archive recreation, compiler selection and installation.
  Run debug, release and sanitizer checks; include Clang where useful.
  Revisit the addressed Build items if any regression fails.

- [ ] Q-002 - Self-contained integration tests
  Complete C-P1.006 with disposable local listeners and certificate
  fixtures; remove external network prerequisites from regular checks.
  Use the actual HTTP/TCP entry points and report failures accurately.

- [ ] Q-003 - Public header and linkage checks
  Compile public headers in isolation, verify declared public symbols
  link, and test C++ consumers where intended. Keep the scope aligned
  with the public API rather than deleting apparently unused symbols.

- [ ] Q-004 - Independent follow-up review
  Run Codex Cloud against an identified current revision after the
  major changes. Preserve original IDs and distinguish new findings
  from regressions. Record exact commands, test results and exclusions.

- [ ] Q-005 - Retire obsolete build entry points when ready
  Decide whether to remove makefile.actual and old.Makefile after
  checking documentation and users of the old build scripts. Keep one
  authoritative build system. Update AGENTS.md accordingly if removed.
