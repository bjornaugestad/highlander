#include "isam_idx.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef CHECK_ISAM

enum { PAGE = 4096, MAX_IDS = 1531 };
static const struct isam_io_ops *io;
static char directory[] = "./isam-stack-XXXXXX";
static char path[sizeof directory + sizeof "/stack.idx"];
static int fd = -1;
static size_t step;
static size_t injected;
static uint64_t record;
static off_t offset;
static const char *operation = "setup";

static void report(const char *function, int line, const char *expr, int cause)
{
    fprintf(stderr, "%s:%d %s step=%zu id=%" PRIu64
        " last_page=%jd offset=%jd errno=%d: %s\n",
        function, line, operation, step, record,
        (intmax_t)(offset / PAGE), (intmax_t)offset, cause, expr);
    fprintf(stderr, "Fixture retained at %s\n", path);
    exit(EXIT_FAILURE);
}

#define CHECK(expr) do { \
    if (!(expr)) \
        report(__func__, __LINE__, #expr, errno); \
} while (0)

static void reopen(void)
{
    struct isam_idx_header h;
    uint64_t pages;
    if (fd >= 0)
        CHECK(isam_io_close(io, fd));

    CHECK(isam_idx_open(io, path, ISAM_IO_OPEN_EXISTING, &fd, &h, &pages));
}

static void reset(void)
{
    if (fd >= 0) {
        CHECK(isam_io_close(io, fd));
        CHECK(isam_io_unlink(io, path));
        fd = -1;
    }

    CHECK(isam_idx_create(isam_io_posix_ops(), path, 4));
    reopen();
}

static void push(uint64_t id)
{
    operation = "push";
    record = id;
    CHECK(isam_idx_record_push(io, fd, MAX_IDS, id));
}

static void pop(uint64_t expected)
{
    operation = "pop";
    record = expected;
    uint64_t actual = UINT64_MAX;
    CHECK(isam_idx_record_pop(io, fd, MAX_IDS, &actual));
    if (actual != expected)
        fprintf(stderr, "Actual ID=%" PRIu64 "\n", actual);

    CHECK(actual == expected);
}

static void geometry(uint64_t records, uint64_t available, uint64_t pages)
{
    struct isam_idx_header h;
    uint64_t n;
    CHECK(isam_idx_read_metadata(io, fd, &h, &n));
    CHECK(n == pages);
    unsigned char top[16];
    CHECK(isam_io_read_exact(io, fd, PAGE, top, sizeof top));
    CHECK(top[0] == 3 && top[4] == records && !top[5]);
    CHECK(isam_io_read_exact(io, fd, 2 * PAGE, top, sizeof top));
    CHECK(top[0] == 1 && top[4] == available && !top[5]);
}

static void check_layout(void)
{
    reset();
    uint64_t id = 45;
    CHECK(isam_idx_record_pop(io, fd, 0, &id) && id == 0);
    geometry(0, 0, 3);
    const uint64_t large = UINT64_C(0x0102030405060708);
    operation = "push 64-bit ID";
    record = large;
    CHECK(isam_idx_record_push(io, fd, large, large));
    operation = "push";
    record = 1;
    CHECK(isam_idx_record_push(io, fd, large, 1));
    geometry(2, 0, 3);
    unsigned char expected[PAGE] = {
        3, [4] = 2, [16] = 8, 7, 6, 5, 4, 3, 2, 1, 1
    };
    unsigned char bytes[PAGE];
    CHECK(isam_io_read_exact(io, fd, PAGE, bytes, sizeof bytes));
    CHECK(memcmp(expected, bytes, sizeof bytes) == 0);
    operation = "pop";
    CHECK(isam_idx_record_pop(io, fd, large, &id) && id == 1);
    expected[4] = 1;
    expected[24] = 0;
    CHECK(isam_io_read_exact(io, fd, PAGE, bytes, sizeof bytes));
    CHECK(memcmp(expected, bytes, sizeof bytes) == 0);
    record = large;
    CHECK(isam_idx_record_pop(io, fd, large, &id) && id == large);
    geometry(0, 0, 3);
    puts("ISAM record stack exact bytes and 64-bit IDs: OK");
}

static bool boundary(uint64_t depth)
{
    return depth <= 1 || (depth >= 509 && depth <= 512) ||
        (depth >= 1021 && depth <= 1023);
}

/* Include both the movable groups and the pages holding those groups.
 * In the second round, reuse a former list page as a listed ID. */
static void check_page_stack(void)
{
    reset();
    operation = "page stack";
    enum { N = 1023 };
    uint64_t model[N];
    for (size_t i = 0; i < N; i++) {
        CHECK(isam_idx_page_alloc(io, fd, &model[i]));
        CHECK(model[i] == i + 3);
    }

    for (step = 0; step < 2; step++) {
        for (size_t i = 0; i < N; i++) {
            CHECK(isam_idx_page_release(io, fd, model[i]));
            if (boundary(i + 1))
                reopen();
        }

        for (size_t i = N; i > 0; i--) {
            uint64_t id;
            CHECK(isam_idx_page_alloc(io, fd, &id) && id == model[i - 1]);
            if (boundary(i - 1))
                reopen();
        }

        geometry(0, 0, N + 3);
        uint64_t tmp = model[0];
        model[0] = model[N - 2];
        model[N - 2] = tmp;
    }

    puts("ISAM two full page groups, promotion and role changes: OK");
}

static void check_boundaries(void)
{
    reset();
    for (step = 1; step <= 3; step++) {
        for (uint64_t i = 1; i <= MAX_IDS; i++) {
            push(i);
            if (boundary(i) || i % 510 == 0 || i % 510 == 1)
                reopen();
        }

        geometry(1, 0, 6);
        for (uint64_t i = MAX_IDS; i > 0; i--) {
            pop(i);
            if (boundary(i) || i % 510 == 0 || i % 510 == 1)
                reopen();
        }

        pop(0);
        geometry(0, 3, 6);
    }

    puts("ISAM record stack four-page reopen and recycling: OK");
}

static void check_model(void)
{
    reset();
    uint64_t model[MAX_IDS];
    size_t depth = 0;
    uint32_t state = 17;
    for (step = 0; step < 10000; step++) {
        state = state * UINT32_C(1664525) + UINT32_C(1013904223);
        if (depth < MAX_IDS && (depth == 0 || (state >> 24) < 145)) {
            uint64_t id = (depth * 97 + 41) % MAX_IDS + 1;
            push(id);
            model[depth++] = id;
        } else {
            pop(model[--depth]);
        }

        if (step % 97 == 0)
            reopen();
    }

    while (depth > 0)
        pop(model[--depth]);

    pop(0);
    puts("ISAM record stack deterministic mixed operations: OK");
}

static void check_damage(void)
{
    /* Two entries, one physical slot. Both IDs are in range.
     * Peek must reject the count before returning the top ID. */
    reset();
    push(1);
    push(2);
    operation = "count exceeds slots";
    const unsigned char one = 1;
    CHECK(isam_io_write_exact(io, fd, PAGE + 24, &one, 1));
    uint64_t top = UINT64_MAX;
    CHECK(!isam_idx_record_peek(io, fd, 1, &top) && errno == EIO);
    CHECK(top == UINT64_MAX);

    reset();
    for (uint64_t i = 1; i <= 511; i++)
        push(i);

    geometry(1, 0, 4);
    operation = "corrupt head or successor";
    const struct { off_t pos; unsigned char value; } bad[] = {
        {0, 1}, {4, 0}, {5, 2}, {8, 2}, {8, 4}, {16, 0}, {17, 9},
        {24, 1}, {4095, 1}, {2 * PAGE, 2}, {2 * PAGE + 4, 253},
        {2 * PAGE + 8, 2}, {2 * PAGE + 16, 0}
    };
    unsigned char before[4 * PAGE], after[sizeof before];
    CHECK(isam_io_read_exact(io, fd, 0, before, sizeof before));
    for (step = 0; step < sizeof bad / sizeof bad[0]; step++) {
        off_t pos = PAGE + bad[step].pos;
        unsigned char saved = before[pos];
        CHECK(saved != bad[step].value);
        before[pos] = bad[step].value;
        CHECK(isam_io_write_exact(io, fd, pos, before + pos, 1));
        uint64_t id = 777;
        CHECK(!isam_idx_record_pop(io, fd, MAX_IDS, &id) && errno == EIO);
        CHECK(id == 777);
        CHECK(isam_io_read_exact(io, fd, 0, after, sizeof after));
        CHECK(memcmp(before, after, sizeof before) == 0);
        before[pos] = saved;
        CHECK(isam_io_write_exact(io, fd, pos, &saved, 1));
    }

    uint64_t unchanged = 777;
    CHECK(!isam_idx_record_pop(io, fd, 510, &unchanged) && errno == EIO);
    CHECK(unchanged == 777);
    CHECK(!isam_idx_record_push(io, fd, MAX_IDS, 511) && errno == EIO);
    pop(511);
    pop(510);
    unsigned char duplicate[8] = {1};
    off_t duplicate_pos = PAGE + 16 + 508 * 8;
    CHECK(isam_io_write_exact(io, fd, duplicate_pos, duplicate, sizeof duplicate));
    uint64_t id = 123;
    CHECK(!isam_idx_record_pop(io, fd, MAX_IDS, &id) && errno == EIO);
    CHECK(id == 123);
    puts("ISAM record stack damaged pages and duplicates: OK");
}

struct fault {
    size_t calls;
    size_t fail_at;
    size_t limit;
    size_t writes;
    size_t dictionary_writes;
    int error;
};

static status_t test_read(void *context, int file, off_t pos, void *dest,
    size_t len, size_t *done)
{
    assert(context != NULL && file >= 0 && pos >= 0);
    assert(dest != NULL && len > 0 && done != NULL);

    struct fault *p = context;
    offset = pos;
    if (++p->calls == p->fail_at) {
        p->error = EACCES;
        return fail(p->error);
    }

    if (len > p->limit)
        len = p->limit;

    return isam_io_read_at(isam_io_posix_ops(), file, pos, dest, len, done);
}

static status_t test_write(void *context, int file, off_t pos, const void *src,
    size_t len, size_t *done)
{
    assert(context != NULL && file >= 0 && pos >= 0);
    assert(src != NULL && len > 0 && done != NULL);

    struct fault *p = context;
    if (pos < PAGE)
        p->dictionary_writes++;

    offset = pos;
    if (++p->calls == p->fail_at) {
        p->error = ENOSPC;
        return fail(p->error);
    }

    if (len > p->limit)
        len = p->limit;

    p->writes++;
    return isam_io_write_at(isam_io_posix_ops(), file, pos, src, len, done);
}

static status_t test_size(void *context, int file, off_t *size)
{
    assert(context != NULL && file >= 0 && size != NULL);

    struct fault *p = context;
    if (++p->calls == p->fail_at) {
        p->error = EBADF;
        return fail(p->error);
    }

    return isam_io_get_size(isam_io_posix_ops(), file, size);
}

/* Restore the same image before each fault, including after torn writes. */
static void exercise_faults(uint64_t add, uint64_t expected)
{
    assert((add == 0) != (expected == 0));

    operation = add ? "inject push" : "inject pop";
    record = add ? add : expected;
    unsigned char image[4 * PAGE], after[sizeof image];
    off_t size;
    CHECK(isam_io_get_size(io, fd, &size) && size > 0 && size <= 4 * PAGE);
    CHECK(isam_io_read_exact(io, fd, 0, image, (size_t)size));
    struct isam_io_ops ops = *io;
    struct fault f;
    ops.context = &f;
    ops.read_at = test_read;
    ops.write_at = test_write;
    ops.get_size = test_size;
    for (step = 1; step < 100; step++) {
        f = (struct fault){ .fail_at = step, .limit = 1700 };
        CHECK(ftruncate(fd, size) == 0);
        CHECK(isam_io_write_exact(isam_io_posix_ops(), fd, 0, image, (size_t)size));
        uint64_t id = UINT64_MAX;
        status_t result = add ? isam_idx_record_push(&ops, fd, MAX_IDS, add)
            : isam_idx_record_pop(&ops, fd, MAX_IDS, &id);
        CHECK(!f.dictionary_writes);
        if (f.calls < step) {
            CHECK(result == success);
            CHECK(add || id == expected);
            return;
        }

        CHECK(result == failure && f.calls == step);
        injected++;
        CHECK(f.error != 0 && errno == f.error);
        CHECK(id == UINT64_MAX);
        if (f.writes == 0) {
            CHECK(isam_io_read_exact(io, fd, 0, after, (size_t)size));
            CHECK(memcmp(image, after, (size_t)size) == 0);
        }
    }

    CHECK(step < 100);
}

/* At depth 510 only the permanent top and page 513 may change.
 * Replay each short transfer failure from those two saved pages. */
static void page_faults(bool release)
{
    operation = release ? "overflow" : "promotion";
    const off_t pos[] = {2 * PAGE, 513 * PAGE};
    unsigned char saved[2][PAGE], after[PAGE];
    for (size_t i = 0; i < 2; i++)
        CHECK(isam_io_read_exact(io, fd, pos[i], saved[i], PAGE));

    struct fault f;
    struct isam_io_ops ops = *io;
    ops.context = &f;
    ops.get_size = test_size;
    for (step = 1; step < 100; step++) {
        for (size_t i = 0; i < 2; i++)
            CHECK(isam_io_write_exact(io, fd, pos[i], saved[i], PAGE));

        f = (struct fault){ .fail_at = step, .limit = 1700 };
        uint64_t id = UINT64_MAX;
        status_t result = release ? isam_idx_page_release(&ops, fd, 513)
            : isam_idx_page_alloc(&ops, fd, &id);
        CHECK(!f.dictionary_writes);
        if (f.calls < step) {
            CHECK(result && (release || id == 513));
            return;
        }

        CHECK(!result && f.calls == step && f.error && errno == f.error);
        CHECK(id == UINT64_MAX);
        injected++;
        if (!f.writes) {
            for (size_t i = 0; i < 2; i++) {
                CHECK(isam_io_read_exact(io, fd, pos[i], after, PAGE));
                CHECK(!memcmp(saved[i], after, PAGE));
            }
        }
    }

    CHECK(step < 100);
}

static void check_faults(void)
{
    reset();
    exercise_faults(1, 0);
    exercise_faults(2, 0);
    exercise_faults(0, 2);
    for (uint64_t i = 2; i <= 510; i++)
        push(i);

    exercise_faults(511, 0);
    exercise_faults(0, 511);
    exercise_faults(511, 0);
    geometry(1, 0, 4);
    exercise_faults(0, 511);
    for (uint64_t i = 510; i > 1; i--)
        pop(i);

    exercise_faults(0, 1);
    geometry(0, 1, 4);
    exercise_faults(1, 0);
    geometry(1, 1, 4);
    pop(1);
    reset();
    for (uint64_t i = 3; i <= 513; i++) {
        uint64_t id;
        CHECK(isam_idx_page_alloc(io, fd, &id) && id == i);
    }

    for (uint64_t i = 3; i < 513; i++)
        CHECK(isam_idx_page_release(io, fd, i));

    page_faults(true);
    reopen();
    page_faults(false);
    printf("ISAM stack short transfers and %zu injected I/O failures: OK\n",
        injected);
}

int main(void)
{
    struct fault trace = { .limit = SIZE_MAX };
    struct isam_io_ops traced = *isam_io_posix_ops();
    traced.context = &trace;
    traced.read_at = test_read;
    traced.write_at = test_write;
    io = &traced;
    CHECK(mkdtemp(directory) != NULL);
    int n = snprintf(path, sizeof path, "%s/stack.idx", directory);
    CHECK(n > 0 && (size_t)n < sizeof path);
    check_layout();
    check_page_stack();
    check_boundaries();
    check_model();
    check_damage();
    check_faults();
    CHECK(!trace.dictionary_writes);
    CHECK(isam_io_close(io, fd));
    CHECK(isam_io_unlink(io, path));
    CHECK(rmdir(directory) == 0);
    return EXIT_SUCCESS;
}
#endif
