#include "isam_profile.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#ifdef CHECK_ISAM

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "profile:%d: %s\n", __LINE__, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static void histogram(void)
{
    struct profile a = {0}, b = {0}, total = {0};
    struct profile_item *p = &total.item[PROFILE_STAT];
    CHECK(profile_bound(p, 500) == 0);
    for (size_t i = 0; i < 1000; i++) {
        struct profile *part = i % 2 ? &a : &b;
        uint64_t ns = i < 500 ? 0 : i < 950 ? 8 : i < 990 ? 9 :
            i < 999 ? 31 : 100;
        profile_sample(&part->item[PROFILE_STAT], ns);
        part->worker_ns += ns;
    }

    profile_collect(&total, &a);
    profile_collect(&total, &b);
    CHECK(p->calls == 1000 && p->max_ns == 100);
    CHECK(profile_bound(p, 500) == 0);
    CHECK(profile_bound(p, 950) == 8);
    CHECK(profile_bound(p, 990) == 16);
    CHECK(profile_bound(p, 999) == 32);
    CHECK(profile_bound(p, 1000) == 100);
}

/* Neither real sync syscall accepts a pipe. Only the measured
 * no-sync control may succeed. */
static void check_sync(const char *mode, int fd, int expected)
{
    assert(mode != NULL && fd >= 0);

    CHECK(profile_configure(mode));
    CHECK(fsync(fd) == -1 && errno == EINVAL);
    struct profile p;
    profile_start();
    int result = fsync(fd);
    CHECK(result == expected && (result == 0 || errno == EINVAL));
    profile_stop(&p);
    CHECK(p.item[PROFILE_SYNC].calls == 1);
    CHECK(fsync(fd) == -1 && errno == EINVAL);
}

int main(void)
{
    histogram();
    int fds[2];
    CHECK(pipe(fds) == 0);
    CHECK(!profile_configure("invalid") && !profile_configure(""));
    check_sync("fsync", fds[1], -1);
    check_sync("fdatasync", fds[1], -1);
    check_sync("none", fds[1], 0);
    CHECK(close(fds[0]) == 0 && close(fds[1]) == 0);
    puts("ISAM profile percentiles and sync controls: OK");
    return EXIT_SUCCESS;
}

#endif
