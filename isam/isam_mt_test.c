#include "isam_check_internal.h"
#include "isam_env_internal.h"
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef CHECK_ISAM

static char directory[] = "./isam-mt-XXXXXX";

static void report(int line, const char *expr, int cause)
{
    fprintf(stderr, "isam_mt_test:%d: %s: %s (fixture %s)\n",
        line, expr, strerror(cause), directory);
    exit(EXIT_FAILURE);
}

#define CHECK(expr) do { \
    if (!(expr)) \
        report(__LINE__, #expr, errno); \
} while (0)

#define THREAD(expr) do { \
    int rc = (expr); \
    if (rc != 0) \
        report(__LINE__, #expr, rc); \
} while (0)

enum operation { ISSUE, INSERT_SLOT, DELETE_SLOT };

struct worker {
    struct isam_file *file;
    enum operation op;
    pthread_mutex_t serial;
    pthread_barrier_t gate;
    uint64_t result;
    char payload;
    uint64_t other_id;
};

/* Only A pauses. B also writes through this backend, including
 * while making independent progress on a different file. */
static _Thread_local struct worker *armed;

static void meet(struct worker *p)
{
    assert(p != NULL);

    int rc = pthread_barrier_wait(&p->gate);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

static status_t write_at(void *context, int fd, off_t offset,
    const void *src, size_t len, size_t *written)
{
    assert(context == NULL && fd >= 0 && offset >= 0);
    assert(src != NULL && len > 0 && written != NULL);

    if (armed != NULL) {
        struct worker *p = armed;
        armed = NULL;
        meet(p);
        meet(p);
    }

    return isam_io_posix_ops()->write_at(context, fd, offset, src, len, written);
}

static void *run(void *arg)
{
    struct worker *p = arg;

    assert(p != NULL && p->file != NULL);
    assert(armed == NULL);

    THREAD(pthread_mutex_lock(&p->serial));
    armed = p;
    switch (p->op) {
    case ISSUE:
        CHECK(isam_unique_id(p->file, &p->result));
        break;
    case INSERT_SLOT:
        CHECK(isam_record_insert(p->file, &p->payload, 1, &p->result));
        break;
    case DELETE_SLOT:
        CHECK(isam_record_delete(p->file, 1));
        break;
    }

    CHECK(armed == NULL);
    THREAD(pthread_mutex_unlock(&p->serial));
    return NULL;
}

enum request { NEXT_ID, INSERT_BYTE, DELETE_AGAIN, RAISE_FLOOR, EXHAUSTED };

/* B runs on the main thread. In the normal suite its trylock
 * establishes contention before A is allowed to finish. */
static void compete(struct worker *p, struct isam_file *b,
    struct isam_file *other, enum request request, bool probe,
    uint64_t *result)
{
    assert(p != NULL && p->file != NULL && b != NULL && other != NULL);
    assert(result != NULL);
    assert(!probe || request == NEXT_ID || request == INSERT_BYTE);

    pthread_t thread;
    THREAD(pthread_create(&thread, NULL, run, p));
    meet(p);

    uint64_t id;
    CHECK(isam_unique_id(other, &id));
    p->other_id++;
    CHECK(id == p->other_id);

    if (!probe) {
        CHECK(pthread_mutex_trylock(&p->serial) == EBUSY);
        meet(p);
        THREAD(pthread_mutex_lock(&p->serial));
    }

    switch (request) {
    case NEXT_ID:
        CHECK(isam_unique_id(b, result));
        break;
    case INSERT_BYTE:
        CHECK(isam_record_insert(b, "B", 1, result));
        break;
    case DELETE_AGAIN:
        CHECK(!isam_record_delete(b, 1) && errno == ENOENT);
        break;
    case RAISE_FLOOR:
        CHECK(isam_set_unique(b, 100));
        break;
    case EXHAUSTED:
        *result = 42;
        CHECK(!isam_unique_id(b, result) && errno == EOVERFLOW);
        CHECK(*result == 42);
        break;
    }

    if (probe)
        meet(p);
    else
        THREAD(pthread_mutex_unlock(&p->serial));

    THREAD(pthread_join(thread, NULL));
}

static void check_byte(struct isam_file *p, uint64_t id, char expected)
{
    assert(p != NULL && id > 0);

    char value;
    size_t len;
    CHECK(isam_record_get(p, id, &value, 1, &len));
    CHECK(len == 1 && value == expected);
}

static void check_pair(const char *name)
{
    assert(name != NULL && *name != '\0');

    char path[128];
    int n = snprintf(path, sizeof path, "%s/%s", directory, name);
    CHECK(n > 0 && (size_t)n + sizeof ".dat" <= sizeof path);
    struct isam_check_error error;
    CHECK(isam_check_pair(isam_io_posix_ops(), path, &error));
    strcpy(path + n, ".dat");
    CHECK(unlink(path) == 0);
    strcpy(path + n, ".idx");
    CHECK(unlink(path) == 0);
}

int main(int argc, char **argv)
{
    bool probe = argc == 2 && strcmp(argv[1], "--probe") == 0;
    CHECK(argc == 1 || probe);
    alarm(60);
    CHECK(mkdtemp(directory) != NULL);
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.write_at = write_at;
    struct isam_env *env = isam_env_new();
    struct isam_schema *schema = isam_schema_new(1, 1);
    struct worker a = { .file = isam_file_new(), .payload = 'A' };
    struct isam_file *b = isam_file_new();
    struct isam_file *other = isam_file_new();
    CHECK(env && schema && a.file && b && other);
    THREAD(pthread_mutex_init(&a.serial, NULL));
    THREAD(pthread_barrier_init(&a.gate, NULL, 2));
    isam_env_set_io_ops(env, &ops);
    CHECK(isam_env_open(env, directory));
    CHECK(isam_file_create(env, "data", schema));
    CHECK(isam_file_create(env, "other", schema));
    CHECK(isam_file_open(a.file, env, "data"));
    CHECK(isam_file_open(b, env, "data"));
    CHECK(isam_file_open(other, env, "other"));

    uint64_t second, slot;
    a.op = ISSUE;
    compete(&a, b, other, NEXT_ID, probe, &second);
    uint64_t first = a.result;
    a.op = INSERT_SLOT;
    compete(&a, b, other, INSERT_BYTE, probe, &slot);
    bool ids = (first == 1 && second == 2) || (first == 2 && second == 1);
    bool slots = (a.result == 1 && slot == 2) || (a.result == 2 && slot == 1);
    bool ok = ids && slots;
    if (!ok)
        fprintf(stderr, "HI-MT-002: IDs=%" PRIu64 ",%" PRIu64
            " slots=%" PRIu64 ",%" PRIu64 " (expected distinct values 1 and 2)\n",
            first, second, a.result, slot);

    CHECK(isam_file_close(a.file));
    CHECK(isam_file_close(b));
    if (ok) {
        CHECK(isam_file_open(a.file, env, "data"));
        CHECK(isam_file_open(b, env, "data"));
        check_byte(b, a.result, 'A');
        check_byte(b, slot, 'B');
        char neighbor = slot == 2 ? 'B' : 'A';
        CHECK(isam_unique_id(b, &second) && second == 3);

        a.op = DELETE_SLOT;
        compete(&a, b, other, DELETE_AGAIN, false, &second);
        a.op = INSERT_SLOT;
        a.payload = 'C';
        compete(&a, b, other, INSERT_BYTE, false, &slot);
        CHECK(a.result == 1 && slot == 3);
        check_byte(b, 1, 'C');
        check_byte(b, 2, neighbor);
        check_byte(b, 3, 'B');

        a.op = ISSUE;
        compete(&a, b, other, RAISE_FLOOR, false, &second);
        CHECK(a.result == 4);
        CHECK(isam_unique_id(b, &second) && second == 100);
        CHECK(isam_set_unique(b, UINT64_MAX));
        compete(&a, b, other, EXHAUSTED, false, &second);
        CHECK(a.result == UINT64_MAX);
        CHECK(isam_file_close(a.file));
        CHECK(isam_file_close(b));
    }

    CHECK(isam_file_close(other));
    CHECK(isam_env_close(env));
    isam_file_free(other);
    isam_file_free(b);
    isam_file_free(a.file);
    isam_schema_free(schema);
    isam_env_free(env);
    THREAD(pthread_barrier_destroy(&a.gate));
    THREAD(pthread_mutex_destroy(&a.serial));
    check_pair("data");
    check_pair("other");
    CHECK(rmdir(directory) == 0);
    alarm(0);
    if (!ok)
        return EXIT_FAILURE;

    puts("ISAM worker handles, IDs, slot allocation and reuse: OK");
    return EXIT_SUCCESS;
}
#endif
