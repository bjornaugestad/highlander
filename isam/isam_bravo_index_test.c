#include "isam_check_internal.h"
#include "isam_file_internal.h"
#include "isam_node.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef CHECK_ISAM

enum { WIDTH = 240, PRIMARY = 1, SECONDARY = 2, WORKERS = 4 };
struct row {
    unsigned char id[WIDTH];
    unsigned char name[WIDTH];
};

static const struct isam_table_spec table = {
    .name = "users", .min_len = sizeof(struct row), .max_len = sizeof(struct row),
    .indexes = {
        [PRIMARY] = { .flags = ISAM_INDEX_UNIQUE, .parts = {{
            .part_len = WIDTH, .key_type = ISAM_KEY_BYTES
        }}},
        [SECONDARY] = { .flags = ISAM_INDEX_UNIQUE, .parts = {{
            .record_offset = offsetof(struct row, name),
            .part_len = WIDTH, .key_type = ISAM_KEY_BYTES
        }}}
    }
};

static char directory[] = "./isam-bravo-index-XXXXXX";
static struct isam_env *env;
static pthread_barrier_t gate;
static size_t count;
static uint64_t *slots;
static _Thread_local size_t current;

static void report(int line, const char *expr, int cause)
{
    fprintf(stderr, "Castle Bravo index:%d: %s (%s, rows=%zu id=%zu errno=%d)\n",
        line, expr, directory, count, current, cause);
    exit(EXIT_FAILURE);
}

#define CHECK(expr) do { if (!(expr)) report(__LINE__, #expr, errno); } while (0)
#define THREAD(expr) do { int rc_ = (expr); \
    if (rc_) report(__LINE__, #expr, rc_); } while (0)

static void meet(void)
{
    int rc = pthread_barrier_wait(&gate);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

/* Long common prefixes force small fanout. ID order is independent
 * of the order in which the two inserts acquire the pair lock. */
static void encode(unsigned char *key, size_t value)
{
    assert(key != NULL && value <= count);

    memset(key, 0, WIDTH);
    for (size_t i = WIDTH; value; value >>= 8)
        key[--i] = (unsigned char)(value & 255);
}

static struct row user(size_t id)
{
    assert(id > 0 && id <= count);

    struct row row;
    encode(row.id, id);
    encode(row.name, count + 1 - id);
    return row;
}

/* A miss is allowed only while racing the initial insert. */
static uint64_t probe(struct isam_file *p, size_t id, uint32_t index)
{
    assert(p != NULL && id > 0 && id <= count);
    assert(index == PRIMARY || index == SECONDARY);

    struct row want = user(id), row = {0};
    if (index == PRIMARY)
        memcpy(row.id, want.id, WIDTH);
    else
        memcpy(row.name, want.name, WIDTH);

    struct row original = row;
    uint64_t slot = 0;
    if (!isam_record_find(p, index, &row, &slot)) {
        CHECK(errno == ENOENT && slot == 0);
        CHECK(!memcmp(&row, &original, sizeof row));
        return 0;
    }

    CHECK(slot > 0 && slot <= count);
    CHECK(!memcmp(&row, &want, sizeof row));
    return slot;
}

static void *worker(void *arg)
{
    assert(arg != NULL);

    const size_t *number = arg;
    size_t lane = *number;
    assert(lane < WORKERS);

    struct isam_file *file = isam_file_open(env, table.name);
    CHECK(file);
    for (current = 1 + lane % 2; current <= count; current += 2) {
        if (lane == 0 && current % 1024 == 1)
            alarm(600);

        uint64_t first = 0, second = 0;
        meet();
        if (lane >= 2) {
            first = probe(file, current, lane == 2 ? PRIMARY : SECONDARY);
            second = probe(file, current, lane == 2 ? SECONDARY : PRIMARY);
            CHECK(!first || first == second);
            if (current > 2) {
                size_t prior = current - 2;
                CHECK(probe(file, prior, PRIMARY) == slots[prior]);
                CHECK(probe(file, prior, SECONDARY) == slots[prior]);
            }
        } else {
            struct row row = user(current);
            CHECK(isam_record_insert(file, &row, &slots[current]));
        }

        meet();
        if (lane >= 2) {
            CHECK(slots[current] > 0 && slots[current] <= count);
            CHECK(!second || second == slots[current]);
            CHECK(probe(file, current, PRIMARY) == slots[current]);
            CHECK(probe(file, current, SECONDARY) == slots[current]);
        }
    }

    CHECK(isam_file_close(file));
    return NULL;
}

static void verify(struct isam_file *p, uint32_t index)
{
    assert(p != NULL && (index == PRIMARY || index == SECONDARY));

    struct isam_tree tree;
    unsigned char page[ISAM_IDX_PAGE_SIZE];
    struct isam_node root;
    CHECK(isam_file_read_lock(p));
    CHECK(isam_tree_read(isam_io_posix_ops(), p->idx_fd, p->schema, index, &tree));
    CHECK(tree.root > 0 && tree.root < tree.npages);
    CHECK(isam_io_read_exact(tree.ops, tree.fd,
        (off_t)tree.root * ISAM_IDX_PAGE_SIZE, page, sizeof page));
    CHECK(isam_node_decode(p->schema, index, page, sizeof page, &root));
    CHECK(root.level >= 2);
    CHECK(isam_file_unlock(p, success));

    for (current = 1; current <= count; current++) {
        if (current % 1024 == 1)
            alarm(600);

        CHECK(probe(p, current, index) == slots[current]);
    }
}

static void run(const char *path)
{
    assert(path != NULL);

    pthread_t threads[WORKERS];
    size_t lanes[WORKERS];
    THREAD(pthread_barrier_init(&gate, NULL, WORKERS));
    for (size_t i = 0; i < WORKERS; i++) {
        lanes[i] = i;
        THREAD(pthread_create(&threads[i], NULL, worker, &lanes[i]));
    }

    for (size_t i = 0; i < WORKERS; i++)
        THREAD(pthread_join(threads[i], NULL));

    THREAD(pthread_barrier_destroy(&gate));
    struct isam_check_error error;
    CHECK(isam_check_pair(isam_io_posix_ops(), path, &error));
    struct isam_file *file = isam_file_open(env, table.name);
    CHECK(file);
    verify(file, PRIMARY);
    verify(file, SECONDARY);
    CHECK(isam_file_close(file));
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    char *end;
    errno = 0;
    unsigned long nrows = strtoul(argv[1], &end, 10);
    if (errno || *end || nrows < 512 || nrows > 1000000 || nrows % 2)
        report(__LINE__, "BRAVO_ROWS must be even, 512..1000000", EINVAL);

    count = nrows;
    slots = calloc(count + 1, sizeof *slots);
    CHECK(slots);
    CHECK(mkdtemp(directory));
    char path[128];
    int n = snprintf(path, sizeof path, "%s/%s", directory, table.name);
    CHECK(n > 0 && (size_t)n + sizeof ".dat" <= sizeof path);
    env = isam_env_open(directory);
    CHECK(env);
    struct isam_file *file = isam_file_build_from_spec(env, &table);
    CHECK(file);
    CHECK(isam_file_close(file));

    alarm(600);
    run(path);
    alarm(0);

    CHECK(isam_env_close(env));
    strcpy(path + n, ".dat");
    CHECK(unlink(path) == 0);
    strcpy(path + n, ".idx");
    CHECK(unlink(path) == 0);
    CHECK(rmdir(directory) == 0);
    free(slots);
    return EXIT_SUCCESS;
}
#endif
