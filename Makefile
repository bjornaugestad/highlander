# Highlander: one makefile, one dependency graph per build directory.
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

CC = gcc
TOOLCHAIN ?= $(notdir $(firstword $(CC)))
TSAN_CC ?= clang
TSAN_TOOLCHAIN ?= $(notdir $(firstword $(TSAN_CC)))
PREFIX ?= $(HOME)
OPENSSL_PREFIX ?=
SYSLIBS ?= -lseccomp -lssl -lcrypto
BDBLIBS ?= -ldb-5.3

META_HEADERS := $(wildcard meta/src/*.h)
HTTP_HEADERS := $(addprefix http/src/, \
	highlander.h http_server.h http_client.h http_request.h \
	http_response.h http_cookie.h general_header.h entity_header.h \
	page_attribute.h dynamic_page.h meta_html.h rfc1738.h)
INCLUDEDIR = $(DESTDIR)$(PREFIX)/include
LIBDIR = $(DESTDIR)$(PREFIX)/lib

# Do not mix destructive goals with builds in one invocation.
DESTRUCTIVE := clean uninstall uninstall-meta uninstall-highlander
ifneq ($(filter $(DESTRUCTIVE),$(MAKECMDGOALS)),)
ifneq ($(filter-out $(DESTRUCTIVE),$(MAKECMDGOALS)),)
$(error Run clean/uninstall separately from build/install/check)
endif
endif

.PHONY: uninstall uninstall-meta uninstall-highlander
uninstall: uninstall-highlander uninstall-meta
uninstall-meta:
	rm -f $(foreach h,$(notdir $(META_HEADERS)),"$(INCLUDEDIR)/$(h)")
	rm -f $(foreach s, _debug _san _tsan,"$(LIBDIR)/libmeta$(s).a") \
		"$(LIBDIR)/libmeta.a"
uninstall-highlander:
	rm -f $(foreach h,$(notdir $(HTTP_HEADERS)),"$(INCLUDEDIR)/$(h)")
	rm -f $(foreach s, _debug _san _tsan,"$(LIBDIR)/libhighlander$(s).a") \
		"$(LIBDIR)/libhighlander.a"

ifeq ($(BUILD),)

# Dispatch each configuration exactly once, even for multiple goals.
# Submakes share the GNU Make jobserver. The configurations run in
# sequence so their tests cannot contend for the same TCP ports.
.NOTPARALLEL:
GOALS := $(or $(MAKECMDGOALS),all)
.PHONY: all gcc debug release san tsan gcc_debug gcc_release gcc_san \
	check check-unit check-integration check-all check-beep check-tsan \
	check-beep-tsan check-beep-all install install-meta \
	install-highlander install-debug install-san clean \
	run-debug run-release run-san run-tsan
all: run-debug run-release run-san run-tsan
gcc: run-debug run-release run-san
debug gcc_debug: run-debug
release gcc_release: run-release
san gcc_san: run-san
tsan: run-tsan
check check-unit check-integration check-all: run-debug run-release run-san run-tsan
check-beep: run-debug
check-tsan check-beep-tsan: run-tsan
check-beep-all: run-debug run-release run-san run-tsan
install install-meta install-highlander: run-release
install-debug: run-debug
install-san: run-san

# The child receives the union of goals for its configuration.
install_goals = $(if $(filter release,$1),\
	$(filter install install-meta install-highlander,$(GOALS)),\
	$(if $(filter install-$1,$(GOALS)),install))
# check (and its alias check-all) includes every test suite.
test_goals = $(if $(filter check check-all,$(GOALS)),check,\
	$(filter check-unit check-integration,$(GOALS)))
beep_goals = $(if $(filter check-beep-all,$(GOALS)),check-beep,\
	$(if $(filter debug,$1),$(filter check-beep,$(GOALS))))
run-debug run-release run-san: run-%:
	+$(MAKE) BUILD=$* \
		$(if $(filter all gcc $* gcc_$*,$(GOALS)),all) \
		$(test_goals) $(call beep_goals,$*) \
		$(call install_goals,$*)

# TSan uses Clang independently of the ordinary build's compiler.
run-tsan:
	+$(MAKE) BUILD=tsan CC="$(TSAN_CC)" TOOLCHAIN="$(TSAN_TOOLCHAIN)" \
		$(if $(filter all tsan,$(GOALS)),all) \
		$(sort $(test_goals) $(if $(filter check-tsan,$(GOALS)),check)) \
		$(if $(filter check-beep-tsan check-beep-all,$(GOALS)),check-beep)

clean:
	rm -rf -- ".build/$(TOOLCHAIN)" ".build/$(TSAN_TOOLCHAIN)"

else

# A single configuration. All libraries and programs use these flags.
OUTDIR := .build/$(TOOLCHAIN)/$(BUILD)
COMMON_CFLAGS := -Wall -Wextra -Wpedantic -Werror -std=gnu17 \
	-Wstrict-prototypes -Wmissing-prototypes -Wwrite-strings \
	-Wshadow -Wcast-align -Wpointer-arith -Wformat-security \
	-Wdouble-promotion -Wuninitialized -Wvla -Wmisleading-indentation \
	-Wconversion -Wsign-conversion -Wbad-function-cast -pthread
ifeq ($(findstring clang,$(CC)),)
COMMON_CFLAGS += -Warith-conversion
endif
COMMON_CPPFLAGS := -Imeta/src -Ihttp/src
ifneq ($(strip $(OPENSSL_PREFIX)),)
COMMON_CPPFLAGS += -I$(OPENSSL_PREFIX)/include
OPENSSL_LDFLAGS := -L$(OPENSSL_PREFIX)/lib
endif

ifeq ($(BUILD),debug)
MODE_CFLAGS := -O0 -g
else ifeq ($(BUILD),release)
STATIC_CFLAGS ?= -fno-pic -fno-PIE -fno-plt \
	-ffunction-sections -fdata-sections
STATIC_LDFLAGS ?= -no-pie
MODE_CFLAGS := -O3 -DNDEBUG -fomit-frame-pointer \
	-fno-asynchronous-unwind-tables -fno-unwind-tables \
	-fno-exceptions -fno-stack-protector $(STATIC_CFLAGS)
MODE_LDFLAGS := $(STATIC_LDFLAGS)
else ifeq ($(BUILD),san)
MODE_CFLAGS := -Og -g -fsanitize=address,undefined,leak \
	-fno-omit-frame-pointer
MODE_LDFLAGS := -fsanitize=address,undefined,leak
else ifeq ($(BUILD),tsan)
MODE_CFLAGS := -Og -g -fsanitize=thread -fno-omit-frame-pointer
MODE_LDFLAGS := -fsanitize=thread
else
$(error Unknown BUILD=$(BUILD))
endif

COMPILE.c = $(CC) $(COMMON_CPPFLAGS) $(CPPFLAGS) \
	$(COMMON_CFLAGS) $(MODE_CFLAGS) $(CFLAGS)
LINK.c = $(CC) $(COMMON_CFLAGS) $(MODE_CFLAGS) $(CFLAGS) \
	$(MODE_LDFLAGS) $(OPENSSL_LDFLAGS) $(LDFLAGS)

META_SRC := $(addprefix meta/src/, \
	meta_convert.c meta_bitset.c meta_process.c meta_pool.c \
	meta_common.c cstring.c meta_error.c gensocket.c meta_map.c \
	meta_list.c connection.c meta_stack.c miscssl.c meta_misc.c \
	meta_regex.c meta_pair.c meta_membuf.c meta_configfile.c \
	tcp_client.c meta_array.c threadpool.c meta_seccomp.c tcp_server.c)
HTTP_SRC := $(addprefix http/src/, \
	cookies.c parse_time.c rfc1738.c send_status_code.c highlander.c \
	html_template_repository.c entity_header.c html_section.c \
	http_client.c attribute.c request.c dynamic_page.c html_buffer.c \
	general_header.c html_menu.c http.c response.c html_template.c \
	http_server.c internals.c)
CHOPPED_SRC := $(addprefix http/src/, \
	parse_time.c rfc1738.c send_status_code.c highlander.c \
	entity_header.c request.c dynamic_page.c general_header.c \
	http.c response.c http_server.c internals.c) \
	$(addprefix meta/src/, \
	tcp_server.c connection.c meta_membuf.c meta_common.c meta_pool.c \
	meta_process.c meta_misc.c meta_convert.c meta_configfile.c \
	meta_error.c meta_pair.c miscssl.c cstring.c threadpool.c \
	gensocket.c meta_seccomp.c)
BEEPCOMMON_SRC := $(wildcard beep/common/*.c)
BEEPDBD_SRC := $(addprefix beep/beepdbd/, \
	main.c dispatch.c handlers_user.c bdb_server.c db_user.c \
	handlers_sub.c db_sub.c handlers_subscriber.c db_subscriber.c \
	handlers_moderator.c db_moderator.c handlers_rule.c db_rule.c \
	handlers_blocked_user.c db_blocked_user.c \
	handlers_post.c db_post.c \
	handlers_comment.c db_comment.c \
	handlers_post_vote.c db_post_vote.c \
	handlers_comment_vote.c db_comment_vote.c)
BEEPDB_CLIENT_SRC := $(wildcard beep/beepdb_client/*.c)
BEEP_CLIENT_SRC := $(wildcard beep/beep_client/*.c)
BEEPD_SRC := $(wildcard beep/beepd/*.c)
BEEPTEST_SRC := beep/tests/bdb_client.c
BEEPCLI_NAMES := user_add user_get user_update user_delete user_list \
	sub_add sub_get sub_update sub_delete sub_list \
	subscriber_add subscriber_get subscriber_delete subscriber_list \
	moderator_add moderator_get moderator_delete moderator_list \
	moderator_update rule_add rule_get rule_update rule_delete rule_list \
	blocked_user_add blocked_user_get blocked_user_delete blocked_user_list \
	blocked_user_update \
	post_add post_get post_update post_delete post_list \
	comment_add comment_get comment_update comment_delete comment_list \
	post_vote_set post_vote_get post_vote_delete post_vote_list \
	comment_vote_set comment_vote_get comment_vote_delete comment_vote_list
BEEPCLI_SRC := $(addprefix beep/tools/, $(addsuffix .c,$(BEEPCLI_NAMES))) \
	beep/tools/cli_common.c

objects = $(addprefix $(OUTDIR)/,$(1:.c=.o))
META_O := $(call objects,$(META_SRC))
HTTP_O := $(call objects,$(HTTP_SRC))
CHOPPED_O := $(addprefix $(OUTDIR)/chopped/,$(CHOPPED_SRC:.c=.o))
BEEPCOMMON_O := $(call objects,$(BEEPCOMMON_SRC))
BEEPDBD_O := $(call objects,$(BEEPDBD_SRC))
BEEPDB_CLIENT_O := $(call objects,$(BEEPDB_CLIENT_SRC))
BEEP_CLIENT_O := $(call objects,$(BEEP_CLIENT_SRC))
BEEPD_O := $(call objects,$(BEEPD_SRC))
BEEPTEST_O := $(call objects,$(BEEPTEST_SRC))
BEEPCLI_O := $(call objects,$(BEEPCLI_SRC))
BEEPCLI := $(addprefix $(OUTDIR)/beep_,$(BEEPCLI_NAMES))
BEEPUSERTEST_O := $(call objects,beep/tests/user_add.c)
BEEP_USER_ADD_TEST := $(OUTDIR)/beep_user_add_check
BEEPFKTEST_O := $(call objects,beep/tests/foreign_keys.c)
BEEP_FK_TEST := $(OUTDIR)/beep_foreign_keys_check
ECHO_O := $(call objects,apps/echoserver/main.c)
HELLO_O := $(call objects,apps/helloworld/main.c)

META := $(OUTDIR)/libmeta.a
HTTP := $(OUTDIR)/libhighlander.a
CHOPPED := $(OUTDIR)/chopped/libchopped.a
BEEPDB_CLIENT := $(OUTDIR)/libbeepdb_client.a
BEEP_CLIENT := $(OUTDIR)/libbeep_client.a
LIBS := $(META) $(HTTP) $(CHOPPED) $(BEEPDB_CLIENT) $(BEEP_CLIENT)
APPS := $(addprefix $(OUTDIR)/,echoserver helloworld choppedworld \
	beepdbd beepdb_client) $(BEEPCLI)
ifneq ($(wildcard beep/beepd/main.c),)
APPS += $(OUTDIR)/beepd
endif

.PHONY: all check check-unit check-integration check-all check-beep clean FORCE \
	install install-meta install-highlander
all: $(LIBS) $(APPS)

# Keep the existing object files if the effective configuration is
# unchanged. A change to compiler, flags or libraries invalidates them.
# Quote shell arguments, including embedded single quotes.
quote = '$(subst ','"'"',$(1))'
FLAGS := $(OUTDIR)/.flags
FORCE:
$(FLAGS): FORCE
	@mkdir -p $(@D)
	@printf '%s\n' $(call quote,CC=$(CC)) $(call quote,AR=$(AR)) \
		$(call quote,COMPILE=$(COMPILE.c)) \
		$(call quote,LINK=$(LINK.c)) \
		$(call quote,SYSLIBS=$(SYSLIBS)) \
		$(call quote,BDBLIBS=$(BDBLIBS)) \
		$(call quote,BEEPCOMMON_SRC=$(BEEPCOMMON_SRC)) \
		$(call quote,BEEPDB_CLIENT_SRC=$(BEEPDB_CLIENT_SRC)) \
		$(call quote,BEEP_CLIENT_SRC=$(BEEP_CLIENT_SRC)) \
		$(call quote,BEEPD_SRC=$(BEEPD_SRC)) > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@

# Private flags cannot propagate to other prerequisites of a target.
$(BEEPCOMMON_O) $(BEEPDBD_O) $(BEEPDB_CLIENT_O) $(BEEP_CLIENT_O) \
$(BEEPD_O) $(BEEPTEST_O) $(BEEPUSERTEST_O) $(BEEPCLI_O) \
$(BEEPFKTEST_O): private EXTRA_CPPFLAGS = -Ibeep/common
$(BEEPDBD_O) $(BEEPFKTEST_O): private EXTRA_CPPFLAGS += -Ibeep/beepdbd
$(BEEPDB_CLIENT_O) $(BEEPTEST_O) $(BEEPUSERTEST_O) \
$(BEEPCLI_O): private EXTRA_CPPFLAGS += -Ibeep/beepdb_client
$(BEEP_CLIENT_O): private EXTRA_CPPFLAGS += -Ibeep/beep_client
$(BEEPD_O): private EXTRA_CPPFLAGS += -Ibeep/beepdb_client -Ibeep/beep_client

$(OUTDIR)/%.o: %.c Makefile $(FLAGS)
	@mkdir -p $(@D)
	$(COMPILE.c) $(EXTRA_CPPFLAGS) -MMD -MP -MF $@.d -c $< -o $@

$(OUTDIR)/chopped/%.o: %.c Makefile $(FLAGS)
	@mkdir -p $(@D)
	$(COMPILE.c) -DCHOPPED=1 -MMD -MP -MF $@.d -c $< -o $@

# Recreate archives: ar rcs alone does not remove obsolete members.
$(META): $(META_O)
$(HTTP): $(HTTP_O)
$(CHOPPED): $(CHOPPED_O)
$(BEEPDB_CLIENT): $(BEEPCOMMON_O) $(BEEPDB_CLIENT_O)
$(BEEP_CLIENT): $(BEEP_CLIENT_O)
$(LIBS): Makefile $(FLAGS)
	@mkdir -p $(@D)
	rm -f $@
	$(AR) rcs $@ $(filter %.o,$^)

$(OUTDIR)/echoserver: $(ECHO_O) $(META)
$(OUTDIR)/helloworld: $(HELLO_O) $(HTTP) $(META)
$(OUTDIR)/choppedworld: $(HELLO_O) $(CHOPPED)
$(OUTDIR)/beepdbd: $(BEEPDBD_O) $(BEEPCOMMON_O) $(META)
$(OUTDIR)/beepdbd: private APP_LIBS = $(BDBLIBS)
$(OUTDIR)/beepdb_client: $(BEEPTEST_O) $(BEEPDB_CLIENT) $(META)
ifneq ($(wildcard beep/beepd/main.c),)
$(OUTDIR)/beepd: $(BEEPD_O) $(BEEPDB_CLIENT) $(HTTP) $(META)
endif
$(BEEPCLI): $(OUTDIR)/beep_%: $(OUTDIR)/beep/tools/%.o \
	$(OUTDIR)/beep/tools/cli_common.o $(BEEPDB_CLIENT) $(META)
$(BEEP_USER_ADD_TEST): $(BEEPUSERTEST_O) $(BEEPDB_CLIENT) $(META)
$(BEEP_FK_TEST): $(BEEPFKTEST_O) \
	$(filter-out $(OUTDIR)/beep/beepdbd/main.o,$(BEEPDBD_O)) \
	$(BEEPCOMMON_O) $(META)
$(BEEP_FK_TEST): private APP_LIBS = $(BDBLIBS)
$(APPS) $(BEEP_USER_ADD_TEST) $(BEEP_FK_TEST): Makefile $(FLAGS)
	@mkdir -p $(@D)
	$(LINK.c) -o $@ $(filter %.o %.a,$^) $(APP_LIBS) $(SYSLIBS)

# Compile the translation unit containing main() with its CHECK macro.
# Other translation units come from the normal archives. Test objects
# are separate from production objects and have their own dependencies.
TEST_O :=
UNIT_TESTS :=
INTEGRATION_TESTS :=
define test
TEST_O += $(OUTDIR)/tests/$(2:.c=.o)
$(4)_TESTS += $(OUTDIR)/$(1)_check
$(OUTDIR)/tests/$(2:.c=.o): private TEST_DEFINE = $(3)
$(OUTDIR)/$(1)_check: $(OUTDIR)/tests/$(2:.c=.o) $(5)
endef
$(eval $(call test,array,meta/src/meta_array.c,CHECK_ARRAY,UNIT,$(META)))
$(eval $(call test,bitset,meta/src/meta_bitset.c,CHECK_BITSET,UNIT,$(META)))
$(eval $(call test,configfile,meta/src/meta_configfile.c,CHECK_CONFIGFILE,UNIT,$(META)))
$(eval $(call test,convert,meta/src/meta_convert.c,CHECK_CONVERT,UNIT,$(META)))
$(eval $(call test,cstring,meta/src/cstring.c,CHECK_CSTRING,UNIT,$(META)))
$(eval $(call test,list,meta/src/meta_list.c,CHECK_LIST,UNIT,$(META)))
$(eval $(call test,membuf,meta/src/meta_membuf.c,CHECK_MEMBUF,UNIT,$(META)))
$(eval $(call test,miscfunc,meta/src/meta_misc.c,CHECK_MISCFUNC,UNIT,$(META)))
$(eval $(call test,pair,meta/src/meta_pair.c,CHECK_PAIR,UNIT,$(META)))
$(eval $(call test,threadpool,meta/src/threadpool.c,CHECK_THREADPOOL,UNIT,$(META)))
$(eval $(call test,pool,meta/src/meta_pool.c,CHECK_POOL,UNIT,$(META)))
$(eval $(call test,regex,meta/src/meta_regex.c,CHECK_REGEX,UNIT,$(META)))
$(eval $(call test,stack,meta/src/meta_stack.c,CHECK_STACK,UNIT,$(META)))
$(eval $(call test,tcp_server,meta/src/tcp_server.c,CHECK_TCP_SERVER,UNIT,$(META)))
$(eval $(call test,tcp_client,meta/src/tcp_client.c,CHECK_TCP_CLIENT,INTEGRATION,$(META)))
$(eval $(call test,http_server,http/src/http_server.c,CHECK_HTTP_SERVER,INTEGRATION,$(HTTP) $(META)))
$(eval $(call test,http_client,http/src/http_client.c,CHECK_HTTP_CLIENT,INTEGRATION,$(HTTP) $(META)))

$(OUTDIR)/tests/%.o: %.c Makefile $(FLAGS)
	@mkdir -p $(@D)
	$(COMPILE.c) -D$(TEST_DEFINE) -MMD -MP -MF $@.d -c $< -o $@

$(UNIT_TESTS) $(INTEGRATION_TESTS): Makefile $(FLAGS)
	@mkdir -p $(@D)
	$(LINK.c) -o $@ $(filter %.o %.a,$^) $(SYSLIBS)

# The existing configfile test expects a fixture in its working dir.
FIXTURE := $(OUTDIR)/test-run/configfile.conf
$(FIXTURE): Makefile
	@mkdir -p $(@D)
	@printf '%s\n' 'logrotate 5' \
		'quotedstring "this is a quoted string"' > $@

ASAN_OPTIONS ?= abort_on_error=1:detect_leaks=1
UBSAN_OPTIONS ?= print_stacktrace=1:halt_on_error=1
TSAN_OPTIONS ?= halt_on_error=1
export ASAN_OPTIONS UBSAN_OPTIONS TSAN_OPTIONS

# Keep the test recipes sequential, even if the build uses make -j.
# check-integration may require local certificates/listeners or network.
check-unit: all $(UNIT_TESTS) $(FIXTURE)
	@set -e; for t in $(UNIT_TESTS); do \
		echo "running $$t"; \
		case $$t in \
		*/configfile_check) (cd "$(OUTDIR)/test-run" && ../configfile_check);; \
		*) "$$t";; \
		esac; \
	done

# Serialise both test loops if requested in the same invocation.
check-integration: all $(INTEGRATION_TESTS) \
	$(if $(filter check check-all check-unit,$(MAKECMDGOALS)),check-unit)
	@set -e; for t in $(INTEGRATION_TESTS); do \
		echo "running $$t"; "$$t"; \
	done
check check-all: check-unit check-integration check-beep

# Do not overlap Beep with other requested test suites.
ifneq ($(filter check check-all check-integration,$(MAKECMDGOALS)),)
check-beep: check-integration
else ifneq ($(filter check-unit,$(MAKECMDGOALS)),)
check-beep: check-unit
endif

# Run against a private, disposable database and listener.
check-beep: $(OUTDIR)/beepdbd $(BEEP_USER_ADD_TEST) $(BEEP_FK_TEST) $(BEEPCLI)
	@set -e; dir=$$(mktemp -d); trap 'rm -rf -- "$$dir"' EXIT; \
		(cd "$$dir" && timeout --kill-after=5s 60s \
			"$(abspath $(BEEP_FK_TEST))")
	BEEP_CLI_DIR="$(abspath $(OUTDIR))" \
	$(SHELL) beep/tests/run-tests.sh "$(abspath $(OUTDIR)/beepdbd)" \
		"$(abspath $(BEEP_USER_ADD_TEST))" \
		"$(abspath beep/tests/user_cli.sh)" \
		"$(abspath beep/tests/user_list.sh)" \
		"$(abspath beep/tests/user_parallel.sh)" \
		"$(abspath beep/tests/sub_cli.sh)" \
		"$(abspath beep/tests/sub_list.sh)" \
		"$(abspath beep/tests/subscriber_cli.sh)" \
		"$(abspath beep/tests/moderator_cli.sh)" \
		"$(abspath beep/tests/rule_cli.sh)" \
		"$(abspath beep/tests/blocked_user_cli.sh)" \
		"$(abspath beep/tests/post_cli.sh)" \
		"$(abspath beep/tests/comment_cli.sh)" \
		"$(abspath beep/tests/post_vote_cli.sh)" \
		"$(abspath beep/tests/comment_vote_cli.sh)" \
		"$(abspath beep/tests/vote_parallel.sh)" \
		"$(abspath beep/tests/user_persistence.sh)" \
		"$(abspath beep/tests/vote_persistence.sh)" --restart \
		"$(abspath beep/tests/user_persistence.sh)" \
		"$(abspath beep/tests/vote_persistence.sh)"

# Only the public Meta and Highlander libraries are currently installed.
INSTALL_SUFFIX ?= $(if $(filter release,$(BUILD)),,_$(BUILD))
install: install-meta install-highlander
install-meta: $(META)
	install -d "$(INCLUDEDIR)" "$(LIBDIR)"
	install -m 644 $(META_HEADERS) "$(INCLUDEDIR)"
	install -m 644 $< "$(LIBDIR)/libmeta$(INSTALL_SUFFIX).a"
install-highlander: $(HTTP)
	install -d "$(INCLUDEDIR)" "$(LIBDIR)"
	install -m 644 $(HTTP_HEADERS) "$(INCLUDEDIR)"
	install -m 644 $< "$(LIBDIR)/libhighlander$(INSTALL_SUFFIX).a"

clean:
	rm -rf -- "$(OUTDIR)"

ALL_O := $(META_O) $(HTTP_O) $(CHOPPED_O) $(BEEPCOMMON_O) \
	$(BEEPDBD_O) $(BEEPDB_CLIENT_O) $(BEEP_CLIENT_O) $(BEEPD_O) \
	$(BEEPTEST_O) $(BEEPUSERTEST_O) $(BEEPFKTEST_O) $(BEEPCLI_O) \
	$(ECHO_O) $(HELLO_O) $(TEST_O)
-include $(addsuffix .d,$(ALL_O))

endif
