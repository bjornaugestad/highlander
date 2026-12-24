#include "isam.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static char directory[] = "./isam-bench-XXXXXX";
static char base[sizeof directory + sizeof "/data"];
static char dat[sizeof base + 4];
static char idx[sizeof base + 4];

static void cleanup(void)
{
    unlink(dat);
    unlink(idx);
    rmdir(directory);
}

static void die(const char *operation)
{
    assert(operation != NULL);

    perror(operation);
    exit(EXIT_FAILURE);
}

static void verify(int ok, const char *operation)
{
    assert(operation != NULL);

    if (!ok) {
        fprintf(stderr, "%s: unexpected benchmark result\n", operation);
        exit(EXIT_FAILURE);
    }
}

static double now(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) == -1)
        die("clock_gettime");

    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void report(size_t len, const char *name, unsigned holes,
    uint32_t count, double start)
{
    assert(name != NULL && count > 0 && len > 0);

    double seconds = now() - start;
    verify(seconds > 0, name);
    double rate = count / seconds;
    printf("%5zu %-8s %5u %10" PRIu32 " %10.3f %12.0f %10.2f\n",
        len, name, holes, count, seconds * 1000, rate,
        rate * (double)len / 1048576);
}

static void scan(struct isam_file *p, size_t len, uint32_t count,
    unsigned holes, uint32_t order)
{
    assert(p != NULL && len >= 4 && len <= 4096);
    assert(count > 0 && holes < 100);

    struct isam_cursor *cursor = isam_cursor_new();
    if (cursor == NULL || !isam_cursor_open(cursor, p, ISAM_INDEX_PHYSICAL,
        order))
        die("cursor open");

    unsigned char record[4096];
    uint32_t live = 0;
    int ascending = order == ISAM_CURSOR_ASCENDING;
    uint64_t previous = ascending ? 0 : UINT64_MAX;
    double start = now();
    status_t result = isam_cursor_first(cursor);
    while (result) {
        uint64_t id;
        size_t actual;
        if (!isam_cursor_get(cursor, &id, record, len, &actual))
            die("cursor get");

        verify(actual == len && id > 0 && id <= count &&
            (ascending ? id > previous : id < previous) &&
            ((id - 1) * 37) % 100 >= holes && record[0] == 3,
            "cursor position or payload");
        previous = id;
        live++;
        result = isam_cursor_next(cursor);
    }

    if (errno != ENOENT)
        die("cursor move");

    verify(live == count / 100 * (100 - holes), "live count");
    report(len, ascending ? "asc" : "desc", holes, live, start);
    if (!isam_cursor_close(cursor))
        die("cursor close");

    isam_cursor_free(cursor);
}

static void read_records(struct isam_file *p, size_t len, uint32_t count,
    int random_order)
{
    assert(p != NULL && len >= 4 && len <= 4096 && count > 0);

    unsigned char record[4096];
    uint32_t seed = 1;
    double start = now();
    for (uint32_t i = 0; i < count; i++) {
        uint64_t id = i + 1;
        if (random_order) {
            seed = seed * UINT32_C(1664525) + UINT32_C(1013904223);
            id = 1 + (((uint64_t)seed * count) >> 32);
        }

        size_t actual;
        if (!isam_record_get(p, id, record, len, &actual))
            die("record get");

        uint32_t stored;
        memcpy(&stored, record, sizeof stored);
        verify(actual == len && stored == id, "record get");
    }

    report(len, random_order ? "random" : "get", 0, count, start);
}

static void check_pair(const char *program, size_t len, uint32_t count)
{
    assert(program != NULL && count > 0 && len > 0);

    struct stat data;
    struct stat index_stat;
    if (stat(dat, &data) || stat(idx, &index_stat))
        die("stat");

    printf("# dat=%jd idx=%jd bytes\n", (intmax_t)data.st_size,
        (intmax_t)index_stat.st_size);
    if (fflush(stdout) == EOF)
        die("flush");

    double start = now();
    pid_t pid = fork();
    if (pid == -1)
        die("fork");

    if (pid == 0) {
        execl(program, program, base, (char *)NULL);
        perror(program);
        _exit(127);
    }

    int status;
    if (waitpid(pid, &status, 0) == -1)
        die("waitpid");

    verify(WIFEXITED(status) && WEXITSTATUS(status) == 0, "bcheck");
    report(len, "bcheck", 0, count, start);
}

static void benchmark(struct isam_env *p, const char *program,
    size_t len, uint32_t count)
{
    assert(p != NULL && program != NULL);
    assert(len >= 4 && len <= 4096 && count > 0 && count % 100 == 0);

    struct isam_file *file = isam_file_new();
    struct isam_schema *schema = isam_schema_new(len, len);
    if (file == NULL || schema == NULL ||
        !isam_file_create(p, "data", schema) || !isam_file_open(file, p, "data"))
        die("create benchmark file");

    isam_schema_free(schema);
    unsigned char record[4096] = {0};
    double start = now();
    for (uint32_t i = 1; i <= count; i++) {
        uint64_t id;
        memcpy(record, &i, sizeof i);
        if (!isam_record_insert(file, record, len, &id))
            die("append");

        verify(id == i, "append ID");
    }

    report(len, "append", 0, count, start);
    read_records(file, len, count, 0);
    read_records(file, len, count, 1);

    memset(record, 2, len);
    start = now();
    for (uint32_t i = 1; i <= count; i++) {
        if (!isam_record_update(file, i, record, len))
            die("update");
    }

    report(len, "update", 0, count, start);
    unsigned char sample[4096];
    size_t actual;
    if (!isam_record_get(file, count, sample, len, &actual))
        die("read updated record");

    verify(actual == len && memcmp(sample, record, len) == 0, "update");

    start = now();
    for (uint32_t i = 1; i <= count; i++) {
        if (!isam_record_delete(file, i))
            die("delete");
    }

    report(len, "delete", 0, count, start);
    memset(record, 3, len);
    start = now();
    for (uint32_t i = 0; i < count; i++) {
        uint64_t id;
        if (!isam_record_insert(file, record, len, &id))
            die("reuse");

        verify(id == count - i, "reuse ID");
    }

    report(len, "reuse", 100, count, start);
    if (!isam_file_close(file) || !isam_env_close(p))
        die("release benchmark database");

    check_pair(program, len, count);

    if (!isam_env_open(p, directory) || !isam_file_open(file, p, "data"))
        die("reopen benchmark database");

    const unsigned ratios[] = {0, 25, 50, 90};
    unsigned previous = 0;
    for (size_t i = 0; i < sizeof ratios / sizeof ratios[0]; i++) {
        unsigned holes = ratios[i];
        for (uint64_t j = 0; j < count; j++) {
            uint64_t rank = (j * 37) % 100;
            if (rank >= previous && rank < holes &&
                !isam_record_delete(file, j + 1))
                die("prepare sparse scan");
        }

        scan(file, len, count, holes, ISAM_CURSOR_ASCENDING);
        scan(file, len, count, holes, ISAM_CURSOR_DESCENDING);
        previous = holes;
    }

    if (!isam_file_close(file))
        die("file close");

    isam_file_free(file);
    if (unlink(dat) || unlink(idx))
        die("remove benchmark files");
}

int main(int argc, char **argv)
{
    assert(argc > 0 && argv != NULL && argv[0] != NULL);

    char *end = NULL;
    unsigned long n = argc == 3 ? strtoul(argv[2], &end, 10) : 0;
    if (n == 0 || n >= UINT32_MAX || n % 100 || *end ||
        strspn(argv[2], "0123456789") != strlen(argv[2])) {
        fprintf(stderr, "Usage: %s bcheck-path records (multiple of 100)\n",
            argv[0]);
        return 2;
    }

    if (mkdtemp(directory) == NULL)
        die("mkdtemp");

    snprintf(base, sizeof base, "%s/data", directory);
    snprintf(dat, sizeof dat, "%s.dat", base);
    snprintf(idx, sizeof idx, "%s.idx", base);
    if (atexit(cleanup) != 0) {
        cleanup();
        return EXIT_FAILURE;
    }

    struct isam_env *env = isam_env_new();
    if (env == NULL || !isam_env_open(env, directory))
        die("environment open");

    printf("# %s, %lu records, buffered I/O, no fsync, single thread\n",
        __VERSION__, n);
    puts("bytes op       holes%      count         ms        ops/s      MiB/s");
    const size_t sizes[] = {64, 256, 1024, 4096};
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++)
        benchmark(env, argv[1], sizes[i], (uint32_t)n);

    if (!isam_env_close(env))
        die("environment close");

    isam_env_free(env);
    return EXIT_SUCCESS;
}
