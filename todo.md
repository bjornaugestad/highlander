# Highlander TODO - Codex Cloud review

Commit: `d28c1965cd7c5dc4a8866bdbb0218fcc2f2d6514`

Reconstructed from the four report source blocks in the uploaded Codex
transcript, including the final amendments. All 105 source findings are
represented: 101 reported confirmed, 4 suspected. Confirmation labels
are Codex classifications, not independent validation of every item.

IDs use the C-P namespace to avoid collisions with previous Beep TODOs.
Priorities are editorial, not Codex severity ratings. References are for
the reviewed commit. Within each module, files are sorted by path and
findings by descending line number.

## Order of work

- First restore reliable builds and real test targets (Build).
- Resolve Beep transaction outcomes, then align daemon and client.
- Resolve process signal and shutdown ordering with the TCP workers.
- Correct connection and HTTP lifecycle and message handling.
- Then address remaining P1/P2 items; decide P3 contracts separately.

## Priority counts

| Priority | Count | Meaning |
|---|---:|---|
| P0 | 12 | First correctness fixes |
| P1 | 72 | Other correctness and test fixes |
| P2 | 17 | API and secondary issues |
| P3 | 4 | Contract decisions / suspected |

## Evidence and limits

Codex reports 51 successful configured test invocations only with local
fixtures and a release linker override. Six HTTP-labelled invocations
were actually TCP checks. Additional checks reported UBSan diagnostics
despite zero exit status. Two installed headers failed standalone
compilation. No concurrency stress or cross-endian test was reported.

This checklist retains the report titles and source locations, with
selected remediation notes and design decisions. It does not reproduce
test harnesses or all detailed report prose. No source was changed or
tested in this reconstruction.

## Build

### Makefile

- [ ] C-P1.001 - Parallel goals can write the same build twice

    Makefile install 70

  Codex: confirmed.

- [ ] C-P1.002 - Release checks use different flags

    Makefile check 63

  Codex: confirmed.

- [ ] C-P1.003 - Failed clean commands report success

    Makefile gcc_clean 55

  Codex: confirmed.

- [ ] C-P1.004 - Default PIE linking rejects release objects

    Makefile gcc_release 49

  Codex: confirmed.

  Match release compiler and linker code models; verify on default-PIE
  toolchains.

- [ ] C-P1.005 - Build and check can select different compilers

    Makefile gcc_debug 43

  Codex: confirmed.

  Use the same compiler selection for every recursive build.

### makefile.actual

- [ ] C-P3.001 - Standalone install requires prior Meta installation

    makefile.actual install-highlander 338

  Codex: suspected.

  Document the Meta prerequisite. Separate installation was an explicit
  design decision.

- [ ] C-P1.006 - The suite assumes an unprovided local test setup

    makefile.actual check 308

  Codex: confirmed.

  Provide reproducible local fixtures and distinguish integration
  prerequisites.

- [ ] C-P1.007 - Removed objects can remain in the archive

    makefile.actual libchopped.a 297

  Codex: confirmed.

- [ ] C-P1.008 - Build option changes leave stale objects

    makefile.actual objects 288

  Codex: confirmed.

- [ ] C-P1.009 - Most checks miss header changes

    makefile.actual tcp_server_check 276

  Codex: confirmed.

- [ ] C-P1.010 - Test programs lack an output directory prerequisite

    makefile.actual array_check 233

  Codex: confirmed.

- [ ] C-P1.011 - The HTTP targets run the wrong programs

    makefile.actual http_client_check 231

  Codex: confirmed.

  Use the actual HTTP test entry points; repair their build first.

## meta

### meta/src/connection.c

- [ ] C-P0.008 - Readiness ignores prefetched bytes

    meta/src/connection.c data_on_socket 526

  Codex: confirmed.

- [ ] C-P0.009 - Integer decoders require one complete read

    meta/src/connection.c connection_read_u64 448

  Codex: confirmed.

- [ ] C-P1.031 - A new connection can inherit old buffered bytes

    meta/src/connection.c connection_close 271

  Codex: confirmed.

### meta/src/connection.h

- [ ] C-P2.005 - Three declared connection accessors cannot link

    meta/src/connection.h connection_get_fd 129

  Codex: confirmed.

### meta/src/gensocket.c

- [ ] C-P1.028 - A TLS read can time out with plaintext ready

    meta/src/gensocket.c ssl_read 635

  Codex: confirmed.

- [ ] C-P1.029 - Shutdown can wait forever for a handshake

    meta/src/gensocket.c ssl_accept 467

  Codex: confirmed.

- [ ] C-P1.030 - A failed bind retains the descriptor

    meta/src/gensocket.c socket_create_server_socket 267

  Codex: confirmed.

### meta/src/gensocket.h

- [ ] C-P2.006 - The socket type getter has no definition

    meta/src/gensocket.h socket_get_type 26

  Codex: confirmed.

### meta/src/meta_configfile.c

- [ ] C-P1.034 - Oversized settings silently change value

    meta/src/meta_configfile.c get_name_and_value 109

  Codex: confirmed.

### meta/src/meta_list.c

- [ ] C-P1.033 - Partial merges lose ownership on allocation failure

    meta/src/meta_list.c list_merge 282

  Codex: confirmed.

### meta/src/meta_process.c

- [ ] C-P2.002 - Service exit codes never reach process_get_exitcode

    meta/src/meta_process.c process_wait_for_shutdown 552

  Codex: confirmed.

  Preserve the joined service result and verify process_get_exitcode.

- [ ] C-P1.019 - Startup failure triggers two independent teardown paths

    meta/src/meta_process.c process_start 497

  Codex: confirmed.

  Review ownership of startup rollback against the existing do/undo
  contract; do not make cleanup idempotent by default.

- [ ] C-P0.007 - Service setup can start threads before SIGTERM is blocked

    meta/src/meta_process.c process_start 482

  Codex: confirmed.

  Install the signal handling contract before any service creates workers.

- [ ] C-P1.020 - Valid empty account fields cause process termination

    meta/src/meta_process.c get_uid_from_etc_passwd 445

  Codex: confirmed.

- [ ] C-P1.021 - Each nonmatching account leaks its split fields

    meta/src/meta_process.c get_uid_from_etc_passwd 444

  Codex: confirmed.

- [ ] C-P1.022 - Partial launch repeats shutdown and misses undo

    meta/src/meta_process.c process_start_services 402

  Codex: confirmed.

  Define the cleanup sequence for a partially launched set of services.

- [ ] C-P1.023 - Service shutdown failures are discarded

    meta/src/meta_process.c shutdown_thread 276

  Codex: confirmed.

### meta/src/meta_seccomp.h

- [ ] C-P1.032 - The release contract contradicts the active implementation

    meta/src/meta_seccomp.h meta_release_perms 13

  Codex: confirmed.

### meta/src/tcp_client.c

- [ ] C-P2.003 - Buffer size settings never resize the buffers

    meta/src/tcp_client.c tcp_client_set_writebuf_size 325

  Codex: confirmed.

- [ ] C-P2.004 - Timeout and retry settings never reach I/O

    meta/src/tcp_client.c tcp_client_set_retries_write 221

  Codex: confirmed.

### meta/src/tcp_client.h

- [ ] C-P2.007 - Endpoint setters are declared without definitions

    meta/src/tcp_client.h tcp_client_set_port 24

  Codex: confirmed.

### meta/src/tcp_server.c

- [ ] C-P1.026 - Releasing root resources leaves a stale TLS context

    meta/src/tcp_server.c destroy_server_ctx 532

  Codex: confirmed.

- [ ] C-P1.027 - Buffer allocation failure leaks buffers

    meta/src/tcp_server.c tcp_server_init 299

  Codex: confirmed.

### meta/src/tcp_server.h

- [ ] C-P2.008 - The advertised socket selector cannot link

    meta/src/tcp_server.h tcp_server_set_unix_socket 55

  Codex: confirmed.

### meta/src/threadpool.c

- [ ] C-P3.004 - Waking producers does not establish their completion

    meta/src/threadpool.c threadpool_destroy 403

  Codex: suspected.

  Decide whether producers may submit concurrently with destruction.
  Document the lifetime contract first.

- [ ] C-P1.024 - Both finish modes drain queued work

    meta/src/threadpool.c threadpool_destroy 386

  Codex: confirmed.

- [ ] C-P1.025 - Idle workers spin while another worker runs

    meta/src/threadpool.c threadpool_exec_thread 121

  Codex: confirmed.

## http

### http/src/cookies.c

- [ ] C-P1.067 - Multiple unversioned cookies become one value

    http/src/cookies.c parse_old_cookie 458

  Codex: confirmed.

- [ ] C-P1.068 - Failed numeric conversion leaks a string

    http/src/cookies.c parse_new_cookie_secure 383

  Codex: confirmed.

- [ ] C-P1.069 - Versioned cookie slices include delimiters

    http/src/cookies.c parse_new_cookie_name 354

  Codex: confirmed.

- [ ] C-P1.070 - A failed setter is reported as success

    http/src/cookies.c parse_cookie_attr 260

  Codex: confirmed.

### http/src/entity_header.c

- [ ] C-P1.065 - Content-MD5 is assigned to Allow

    http/src/entity_header.c parse_content_md5 503

  Codex: confirmed.

- [ ] C-P1.066 - The content type predicate sees recycled state

    http/src/entity_header.c entity_header_content_type_is 229

  Codex: confirmed.

### http/src/general_header.c

- [ ] C-P1.062 - Multiple cache directives lose their first member

    http/src/general_header.c parse_cache_control 1012

  Codex: confirmed.

- [ ] C-P1.063 - Most cache directives lack a final CRLF

    http/src/general_header.c send_cachecontrol 815

  Codex: confirmed.

- [ ] C-P1.064 - only-if-cached is never serialized

    http/src/general_header.c cachecontrol_field_set 688

  Codex: confirmed.

### http/src/highlander.c

- [ ] C-P0.011 - Closing paths discard buffered responses

    http/src/highlander.c serviceConnection2 293

  Codex: confirmed.

- [ ] C-P1.035 - HEAD sends the entity

    http/src/highlander.c serviceConnection2 267

  Codex: confirmed.

### http/src/http_client.c

- [ ] C-P0.010 - The second GET reuses live message state

    http/src/http_client.c http_client_get 74

  Codex: confirmed.

### http/src/http_client.h

- [ ] C-P2.013 - The advertised POST entry point does not link

    http/src/http_client.h http_client_post 22

  Codex: confirmed.

### http/src/http_cookie.h

- [ ] C-P2.012 - Installed headers rely on include order

    http/src/http_cookie.h cookie_dump 20

  Codex: confirmed.

### http/src/http_request.h

- [ ] C-P2.014 - Nine request setters lack definitions

    http/src/http_request.h request_set_www_authenticate 163

  Codex: confirmed.

- [ ] C-P2.015 - Both content type helpers lack definitions

    http/src/http_request.h request_get_content_type 90

  Codex: confirmed.

### http/src/http_response.h

- [ ] C-P2.016 - The declared cache-control string setter is absent

    http/src/http_response.h response_set_cache_control 44

  Codex: confirmed.

### http/src/http_server.c

- [ ] C-P2.009 - The latency check measures process CPU time

    http/src/http_server.c check_response_time 1229

  Codex: confirmed.

- [ ] C-P1.036 - A wrong body still passes the server test

    http/src/http_server.c make_request 1209

  Codex: confirmed.

- [ ] C-P1.037 - The real server test fails to compile

    http/src/http_server.c make_request 1196

  Codex: confirmed.

- [ ] C-P2.010 - Explicit zero retries are ignored

    http/src/http_server.c http_server_configure 1016

  Codex: confirmed.

- [ ] C-P1.038 - Logging errors leave a closed stream installed

    http/src/http_server.c http_server_add_logentry 842

  Codex: confirmed.

- [ ] C-P1.039 - Logging state races across workers

    http/src/http_server.c http_server_add_logentry 769

  Codex: confirmed.

- [ ] C-P2.011 - Two rotations within one second overwrite a log

    http/src/http_server.c rotate_if_needed 721

  Codex: confirmed.

- [ ] C-P1.040 - The log mutex is destroyed before workers finish

    http/src/http_server.c http_server_free 253

  Codex: confirmed.

- [ ] C-P1.041 - Pool allocation failure leaves a dangling pages pointer

    http/src/http_server.c http_server_free_page_structs 231

  Codex: confirmed.

### http/src/request.c

- [ ] C-P1.055 - Connection directives never update persistence

    http/src/request.c parse_request_headerfield 2062

  Codex: confirmed.

- [ ] C-P1.056 - Empty query values are treated as decoding errors

    http/src/request.c decode_uri_param_value 1734

  Codex: confirmed.

- [ ] C-P1.057 - A split POST body is rejected

    http/src/request.c read_posted_content 1552

  Codex: confirmed.

- [ ] C-P1.058 - An attached POST entity is never sent

    http/src/request.c request_send 1529

  Codex: confirmed.

- [ ] C-P1.059 - Comma-separated options are joined without delimiters

    http/src/request.c req_parse_multivalued_fields 980

  Codex: confirmed.

- [ ] C-P1.060 - A form name can consume the next field

    http/src/request.c request_get_field_namelen 797

  Codex: confirmed.

- [ ] C-P1.061 - Media negotiation uses a substring test

    http/src/request.c request_accepts_media_type 674

  Codex: confirmed.

### http/src/response.c

- [ ] C-P0.012 - Short reads silently truncate successful responses

    http/src/response.c response_receive 1645

  Codex: confirmed.

- [ ] C-P1.042 - Redirects leave their bodies in the stream

    http/src/response.c response_receive 1612

  Codex: confirmed.

- [ ] C-P1.043 - Empty chunked entities fail and trailers remain unread

    http/src/response.c read_chunked_response 1582

  Codex: confirmed.

- [ ] C-P1.044 - A chunk length error leaks earlier chunks

    http/src/response.c read_chunked_response 1547

  Codex: confirmed.

- [ ] C-P1.045 - The failure return can leave the error unset

    http/src/response.c response_send 1117

  Codex: confirmed.

- [ ] C-P1.071 - Chunked output advertises two incompatible formats

    http/src/response.c response_send 1092

  Codex: confirmed.

- [ ] C-P1.046 - File read errors are reported as success

    http/src/response.c send_entire_file 1030

  Codex: confirmed.

- [ ] C-P1.047 - Changing ownership can free caller-owned data

    http/src/response.c response_set_content_buffer 960

  Codex: confirmed.

- [ ] C-P1.048 - Recycling loses an owned body

    http/src/response.c response_recycle 951

  Codex: confirmed.

- [ ] C-P1.049 - Chopped responses retain previous bodies

    http/src/response.c response_recycle 936

  Codex: confirmed.

- [ ] C-P1.050 - Failed cookie-list replacement breaks the pool

    http/src/response.c response_recycle 933

  Codex: confirmed.

- [ ] C-P1.051 - Disabled cookie attributes appear on the wire

    http/src/response.c create_cookie_string 450

  Codex: confirmed.

- [ ] C-P1.052 - The cookie value is serialized twice

    http/src/response.c create_cookie_string 434

  Codex: confirmed.

- [ ] C-P1.053 - Age runs into the next header

    http/src/response.c send_age 251

  Codex: confirmed.

- [ ] C-P1.054 - Chopped file responses lack path storage

    http/src/response.c response_new 204

  Codex: confirmed.

### http/src/rfc1738.c

- [ ] C-P1.072 - Encoding a slice can fail despite ample space

    http/src/rfc1738.c rfc1738_encode 121

  Codex: confirmed.

## beep

### beep/beepdbd/bdb_server.c

- [ ] C-P1.013 - Close errors cannot reach the caller

    beep/beepdbd/bdb_server.c bdb_server_shutdown_func 403

  Codex: confirmed.

  Propagate cleanup errors without requiring redundant pointer clearing.

- [ ] C-P1.014 - Failed open leaves created database handles behind

    beep/beepdbd/bdb_server.c open_databases 264

  Codex: confirmed.

  Respect the separate create/open phases and ensure each created handle
  is released once on failure.

- [ ] C-P1.015 - Sequence cleanup skips the failed and later handles

    beep/beepdbd/bdb_server.c open_sequences 180

  Codex: confirmed.

  Check ownership in each creation/opening phase; includes the earlier
  P0.034 finding.

- [ ] C-P3.002 - Two server objects would share mutable handles

    beep/beepdbd/bdb_server.c bdb_server_get_db 97

  Codex: suspected.

  Decide whether multiple instances in one process are supported; no
  redesign if single-instance is intentional.

### beep/beepdbd/db_user.c

- [ ] C-P0.001 - A failed begin leads to rollback of a null transaction

    beep/beepdbd/db_user.c bdb_user_add 135

  Codex: confirmed.

  Return failure when transaction creation fails; clean up only an owned
  transaction. Previously tracked as P0.033.

- [ ] C-P0.002 - Commit failure is reported as a successful insert

    beep/beepdbd/db_user.c bdb_user_add 130

  Codex: confirmed.

  Check commit status before publishing a database ID. Previously tracked
  as P0.032.

- [ ] C-P1.012 - A failed insert leaves the caller's User marked as stored

    beep/beepdbd/db_user.c bdb_user_add 114

  Codex: confirmed.

  Preserve the documented caller object state on failure.

### beep/beepdbd/main.c

- [ ] C-P0.003 - Database teardown precedes the last client callback

    beep/beepdbd/main.c main 157

  Codex: confirmed.

  Make the shutdown ordering explicit: finish callbacks before destroying
  their database dependencies.

- [ ] C-P0.004 - Workers start before the signal mask is installed

    beep/beepdbd/main.c main 137

  Codex: confirmed.

  Coordinate with the process startup fix; early TCP initialization must
  obey the same signal contract.

- [ ] C-P2.017 - The transport option has no effect

    beep/beepdbd/main.c main 125

  Codex: confirmed.

- [ ] C-P0.005 - Failure and success have the same reply status

    beep/beepdbd/main.c user_add_handler 69

  Codex: confirmed.

  Define and propagate the failure result consistently through the daemon
  and client.

### beep/common/beep_user.h

- [ ] C-P2.001 - Common declarations have no linkable client API

    beep/common/beep_user.h user_update 42

  Codex: confirmed.

### beep/common/cbuf.c

- [ ] C-P1.016 - The embedded serialization check cannot build

    beep/common/cbuf.c main 506

  Codex: confirmed.

- [ ] C-P0.006 - TCP fragmentation breaks otherwise valid records

    beep/common/cbuf.c readbuf_blob 472

  Codex: confirmed.

- [ ] C-P1.017 - Empty strings and blobs fail in assertion builds

    beep/common/cbuf.c readbuf_string 451

  Codex: confirmed.

- [ ] C-P3.003 - Floating point fields depend on host representation

    beep/common/cbuf.c writebuf_double 161

  Codex: suspected.

  Decide portability requirements before changing the established wire
  format.

### beep/tests/bdb_client.c

- [ ] C-P1.018 - A server error exits the test successfully

    beep/tests/bdb_client.c main 84

  Codex: confirmed.

