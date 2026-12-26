TOOLCHAIN ?= gcc
CC = $(TOOLCHAIN)
AR ?= ar
BUILD ?= debug
CFLAGS += -std=gnu17 -Wall -Wextra -Wpedantic -Werror \
    -Wstrict-prototypes -Wmissing-prototypes -Wshadow -Wconversion \
    -Wsign-conversion -Wenum-conversion -pthread
ifeq ($(BUILD),release)
CPPFLAGS += -DNDEBUG
CFLAGS += -O2
else ifeq ($(BUILD),sanitize)
CFLAGS += -Og -g -fno-omit-frame-pointer -fsanitize=address,undefined \
    -fno-sanitize-recover=all
LDFLAGS += -fsanitize=address,undefined
else ifeq ($(BUILD),coverage)
CPPFLAGS += -DNDEBUG
CFLAGS += -O0 -g --coverage -fprofile-abs-path
LDFLAGS += --coverage
else ifeq ($(BUILD),debug)
CFLAGS += -Og -g
else
$(error Unsupported BUILD: $(BUILD))
endif

out = .build/$(TOOLCHAIN)/$(BUILD)
sources = isam_schema.c isam_key.c isam_env.c isam_file.c isam_tx.c \
    isam_record.c isam_cursor.c isam_check.c isam_io.c isam_io_posix.c \
    isam_dat.c isam_idx.c isam_page.c isam_bitset.c isam_node.c
objects = $(sources:%.c=$(out)/%.o)

# Keep compiler diagnostics visible during quiet test builds.
ifneq ($(filter castle-bravo castle-bravo-index check toolcheck fullcheck sanitize valgrind,$(MAKECMDGOALS)),)
.SILENT:
endif

targets := all bcheck benchmark castle-bravo castle-bravo-index check clean \
    coverage fullcheck hello help \
    mtmulti mtprobe mtstress profile profile-scale run-benchmark sanitize toolcheck valgrind

.PHONY: $(targets)
all: $(out)/libisam.a $(out)/bcheck

bcheck: $(out)/bcheck

hello: $(out)/hello

$(out)/hello: examples/hello.c isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) -I. $(CFLAGS) $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

help.all           := Build libisam.a and bcheck (default)
help.bcheck        := Build the read-only consistency checker
help.benchmark     := Run the benchmark with a release build
help.castle-bravo  := Run indexed and physical stress tests (BRAVO_ROWS, BRAVO_ROUNDS, MT_SEED)
help.castle-bravo-index := Race indexed CRUD and bidirectional scans (BRAVO_ROWS, MT_SEED)
help.check         := Run tests quietly, report failures (make -k to continue)
help.clean         := Remove all build artifacts
help.coverage      := Run tests and report GCC code coverage
help.fullcheck     := Run toolcheck with both GCC and Clang
help.hello         := Build the fixed-length CRUD example
help.help          := List targets and their descriptions
help.mtmulti       := Exercise concurrent access to four tables (MT_JITTER=1 optional)
help.mtprobe       := Test lock contention, cursors and ID allocation
help.mtstress      := Stress-test concurrent CRUD on one table (MT_JITTER=1 optional)
help.profile       := Profile locks and I/O (MT_SYNC=fsync, fdatasync or none)
help.profile-scale := Profile mixed CRUD with 1, 2, 4, 8, 16 and 32 workers
help.run-benchmark := Run the benchmark with the selected build
help.sanitize      := Run tests with AddressSanitizer and UBSan
help.toolcheck     := Run debug, release and sanitizer tests
help.valgrind      := Run debug tests under Valgrind Memcheck

help:
	@printf '%-18s %s\n' $(foreach t,$(targets),$(t) '$(help.$(t))')

$(out)/%.o: %.c isam.h
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(out)/libisam.a: $(objects)
	$(AR) rcs $@ $^

$(out)/isam_test: isam_test.c isam_handle_internal.h isam_test_file.h isam_codec.h isam_key.h isam_bitset.h isam_io.h \
    isam_dat.h isam_idx.h isam_env_internal.h isam_file_internal.h isam_check_internal.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

$(out)/bcheck: bcheck.c isam_env_internal.h isam_check_internal.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

$(out)/isam_stack_test: isam_stack_test.c isam_idx.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

$(out)/isam_node_test: isam_node_test.c isam_node.h isam_idx.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

$(out)/isam_leaf_test: isam_leaf_test.c isam_node.h isam_idx.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

$(out)/isam_tree_test: isam_tree_test.c isam_node.h isam_check_internal.h isam_bitset.h isam_idx.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

$(out)/isam_split_test: isam_split_test.c isam_node.h isam_bitset.h isam_idx.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

$(out)/isam_growth_test: isam_growth_test.c isam_node.h isam_check_internal.h isam_bitset.h isam_idx.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

$(out)/isam_wrap_test: isam_wrap_test.c isam_handle_internal.h isam_check_internal.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) \
	    -Wl,--wrap=pthread_key_create,--wrap=pthread_setspecific \
	    -Wl,--wrap=calloc,--wrap=malloc,--wrap=strdup,--wrap=asprintf \
	    -Wl,--wrap=fstat,--wrap=fsync,--wrap=flock,--wrap=close $(LDLIBS) -o $@

$(out)/isam_error_test: isam_error_test.c isam_handle_internal.h isam_test_file.h isam_dat.h isam_env_internal.h \
    isam_file_internal.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

$(out)/isam_handles_test: isam_handles_test.c isam_handle_internal.h isam_test_file.h isam_env_internal.h \
    isam_file_internal.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

$(out)/isam_mt_test: isam_mt_test.c isam_handle_internal.h isam_test_file.h isam_env_internal.h isam_check_internal.h \
    isam_file_internal.h isam_idx.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) \
	    -Wl,--wrap=pthread_rwlock_rdlock,--wrap=pthread_rwlock_wrlock $(LDLIBS) -o $@

mtprobe: $(out)/isam_mt_test
	$(runner) $<

MT_ROUNDS ?= 1000
MT_SEED ?= 42
MT_JITTER ?= 0
BRAVO_ROUNDS ?= 100000
BRAVO_ROWS ?= 4096

castle-bravo: $(out)/isam_bravo_test castle-bravo-index
	$(runner) $< "$(BRAVO_ROUNDS)" "$(MT_SEED)"

castle-bravo-index: $(out)/isam_bravo_index_test
	$(runner) $< "$(BRAVO_ROWS)" "$(MT_SEED)"

$(out)/isam_bravo_index_test: isam_bravo_index_test.c isam_check_internal.h \
    isam_file_internal.h isam_node.h isam_idx.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

$(out)/isam_bravo_test: isam_bravo_test.c isam_check_internal.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

mtmulti: $(out)/isam_mt_multi
	$(runner) $< "$(MT_ROUNDS)" "$(MT_SEED)" "$(MT_JITTER)"

$(out)/isam_mt_multi: isam_mt_multi.c isam_handle_internal.h isam_mt_jitter.h \
    isam_env_internal.h isam_check_internal.h \
    isam_file_internal.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) \
	    -Wl,--wrap=pthread_rwlock_rdlock,--wrap=pthread_rwlock_wrlock $(LDLIBS) -o $@

MT_THREADS ?= 8
MT_OPERATIONS ?= 20000

mtstress: $(out)/isam_mt_stress
	$(runner) $< "$(MT_THREADS)" "$(MT_OPERATIONS)" "$(MT_SEED)" "$(MT_JITTER)"

$(out)/isam_mt_stress: isam_mt_stress.c isam_handle_internal.h isam_mt_jitter.h \
    isam_env_internal.h isam_check_internal.h isam_dat.h \
    isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< $(out)/libisam.a $(LDFLAGS) \
	    -Wl,--wrap=pthread_rwlock_unlock $(LDLIBS) -o $@

# Profile the same archive as the normal workers, without jitter.
MT_SYNC ?= fsync
profile_wrap = -Wl,--wrap=pthread_rwlock_rdlock,--wrap=pthread_rwlock_wrlock \
    -Wl,--wrap=pthread_rwlock_unlock,--wrap=pread,--wrap=pwrite,--wrap=fstat,--wrap=fsync

$(out)/isam_profile_test: isam_profile_test.c isam_profile.c isam_profile.h
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM $< isam_profile.c \
	    $(LDFLAGS) $(profile_wrap) $(LDLIBS) -o $@

$(out)/profile_%: isam_mt_%.c isam_handle_internal.h isam_profile.c isam_profile.h isam_mt_jitter.h \
    isam_env_internal.h isam_file_internal.h isam_check_internal.h \
    isam_dat.h isam_io.h isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCHECK_ISAM -DISAM_PROFILE $< isam_profile.c \
	    $(out)/libisam.a $(LDFLAGS) $(profile_wrap) $(LDLIBS) -o $@

profile: $(out)/profile_stress $(out)/profile_multi
	@case "$(MT_SYNC)" in fsync|fdatasync|none) ;; *) echo "Invalid MT_SYNC" >&2; exit 1 ;; esac
	@echo "=== $(TOOLCHAIN) $(BUILD) profile (no jitter) ==="
	$(runner) $(out)/profile_stress "$(MT_THREADS)" "$(MT_OPERATIONS)" "$(MT_SEED)" 0
	MT_SYNC="$(MT_SYNC)" $(runner) $(out)/profile_multi "$(MT_ROUNDS)" "$(MT_SEED)" 0

profile-scale: $(out)/profile_stress
	@echo "=== $(TOOLCHAIN) $(BUILD) mixed CRUD scaling (no jitter or sync) ==="
	@set -e; for n in 1 2 4 8 16 32; do \
	    $(runner) $< "$$n" "$(MT_OPERATIONS)" "$(MT_SEED)" 0 scale; \
	done

BENCH_RECORDS ?= 10000

benchmark:
	$(MAKE) run-benchmark BUILD=release

run-benchmark: $(out)/isam_bench $(out)/bcheck
	$< $(out)/bcheck "$(BENCH_RECORDS)"

$(out)/isam_bench: isam_bench.c isam.h $(out)/libisam.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(out)/libisam.a $(LDFLAGS) $(LDLIBS) -o $@

# Keep configurations separate even when the caller uses -j.
.NOTPARALLEL: fullcheck toolcheck run-suite
.PHONY: check-gcc check-clang check-debug check-release

toolcheck: check-debug check-release sanitize

check-debug check-release:
	$(MAKE) --no-print-directory check BUILD=$(@:check-%=%)

coverage:
	rm -rf .build/gcc/coverage
	$(MAKE) check TOOLCHAIN=gcc BUILD=coverage
	cd .build/gcc/coverage && LC_ALL=C gcov -bcr -s "$(CURDIR)" \
	    $(sources:.c=.gcno) bcheck*.gcno > gcov.txt
	cd .build/gcc/coverage && LC_ALL=C awk -f ../../../coverage.awk \
	    $(sources:=.gcov) bcheck.c.gcov > summary.txt
	cat .build/gcc/coverage/summary.txt

fullcheck: check-gcc check-clang

check-gcc check-clang:
	$(MAKE) --no-print-directory toolcheck TOOLCHAIN=$(@:check-%=%)

sanitize:
	$(MAKE) --no-print-directory check BUILD=sanitize

# The CLI tests expect exit codes 0, 1 and 2. Reserve 99 for Memcheck.
valgrind:
	$(MAKE) --no-print-directory check BUILD=debug runner="valgrind --quiet --trace-children=yes \
	    --leak-check=full --error-exitcode=99"

# Build in parallel, then run each case as a separate make target.
tests := isam_test isam_stack_test isam_node_test isam_leaf_test \
    isam_tree_test isam_split_test isam_growth_test isam_wrap_test \
    isam_error_test isam_handles_test isam_mt_test isam_mt_stress \
    isam_mt_multi isam_profile_test isam_bravo_test isam_bravo_index_test
cases := $(addprefix run-,$(tests)) run-scale run-stress run-fsync \
    run-fdatasync run-none run-bcheck run-hello run-flags

check: $(addprefix $(out)/,$(tests) profile_stress profile_multi bcheck hello)
	$(MAKE) --no-print-directory run-suite

.PHONY: run-suite $(cases)
run-suite: $(cases)

run-isam_bravo_test: args := 4400 42
run-isam_bravo_index_test: args := 512 42
run-isam_mt_stress: args := 8 512 "$(MT_SEED)" "$(MT_JITTER)"
run-isam_mt_multi: args := 8 "$(MT_SEED)" "$(MT_JITTER)"
run-scale: command = $(runner) $(out)/profile_stress 1 256 42 0 scale
run-stress: command = $(runner) $(out)/profile_stress 8 512 42 0
run-fsync: command = MT_SYNC=fsync $(runner) $(out)/profile_multi 257 42 0
run-fdatasync run-none: command = MT_SYNC=$(@:run-%=%) $(runner) $(out)/profile_multi 4 42 0
run-bcheck: command = sh bcheck_test.sh $(out)/isam_test $(out)/bcheck $(runner)
run-hello: command = sh examples/hello_test.sh $(out)/hello $(out)/bcheck $(out)/isam_test $(runner)
run-flags: command = sh isam_flags_test.sh $(CC) $(CPPFLAGS) $(CFLAGS)

# Preserve stderr, including sanitizer diagnostics. Replay stdout on failure.
$(addprefix run-,$(tests)): command = $(runner) $(out)/$(@:run-%=%) $(args)
$(cases):
	@output=$$($(command)) || { \
	    status=$$?; \
	    printf '%s\n' "FAILED: $(TOOLCHAIN) $(BUILD) $@" "$$output" >&2; \
	    exit "$$status"; \
	}

clean:
	rm -rf .build

-include $(objects:.o=.d)
