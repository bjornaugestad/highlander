#include "isam_check_internal.h"
#include "isam_file_internal.h"
#include "isam_node.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef CHECK_ISAM

enum { WIDTH = 240, PRIMARY = 1, SECONDARY = 2, WORKERS = 8 };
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
static size_t *order;
static size_t *published;
static uint32_t seed;
static _Thread_local size_t lane;
static _Thread_local size_t round_no;
static _Thread_local size_t current;

static _Noreturn void report(int line, const char *expr, int cause)
{
    fprintf(stderr, "Castle Bravo index:%d: %s (%s, rows=%zu seed=%u "
        "lane=%zu round=%zu id=%zu errno=%d)\n",
        line, expr, directory, count, seed, lane, round_no, current, cause);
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

/* A miss must leave both caller outputs intact. */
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

static uint32_t random_value(uint32_t *state)
{
    assert(state != NULL);

    *state = *state * 1664525u + 1013904223u;
    return *state;
}

static void schedule(void)
{
    order = calloc(count, sizeof *order);
    published = calloc(count + 1, sizeof *published);
    CHECK(order && published);
    for (size_t i = 0; i < count; i++)
        order[i] = i + 1;

    uint32_t state = seed;
    if (seed) {
        for (size_t i = count; i > 1; i--) {
            size_t j = random_value(&state) % i;
            size_t tmp = order[j];
            order[j] = order[i - 1];
            order[i - 1] = tmp;
        }
    }

    for (size_t i = 0; i < count; i++)
        published[order[i]] = i / 2;
}

struct read_result {
    enum isam_mode mode;
    size_t query;
    struct row row;
    uint64_t slot;
};

static size_t user_id(uint32_t index, size_t key)
{
    assert(index == PRIMARY || index == SECONDARY);
    assert(key > 0 && key <= count);

    return index == PRIMARY ? key : count + 1 - key;
}

/* The slot for a racing insert is checked after the second barrier. */
static void read_one(struct isam_cursor *p, struct read_result *result,
    size_t anchor, uint32_t *state)
{
    assert(p != NULL && result != NULL && state != NULL);
    assert(anchor <= count && lane >= 2 && lane < WORKERS);

    if (lane == 6) {
        static const enum isam_mode modes[] = { ISAM_EQ, ISAM_GE, ISAM_GT };
        result->mode = modes[random_value(state) % 3];
        result->query = round_no % 2 ? current : 1 + random_value(state) % count;
        encode(result->row.id, result->query);
    } else {
        bool reverse = lane == 7 ? (round_no / 7) % 2 != 0 : lane % 2 != 0;
        if (anchor)
            result->mode = reverse ? ISAM_PREV : ISAM_NEXT;
        else
            result->mode = reverse ? ISAM_LAST : ISAM_FIRST;
    }

    errno = 0;
    if (isam_cursor_read(p, &result->row, &result->slot, result->mode)) {
        CHECK(result->slot > 0 && result->slot <= count);
    } else {
        CHECK(errno == ENOENT && result->slot == 0);
    }
}

/* Include every earlier insert. Of the two racing inserts only a
 * returned hit needs to be visible. Neither may hide a closer row. */
static size_t check_read(const struct read_result *p, size_t anchor, uint32_t index)
{
    assert(p != NULL && anchor <= count);
    assert(index == PRIMARY || index == SECONDARY);

    size_t key;
    switch (p->mode) {
    case ISAM_FIRST: key = 1; break;
    case ISAM_LAST: key = count; break;
    case ISAM_NEXT: key = anchor + 1; break;
    case ISAM_PREV: key = anchor - 1; break;
    case ISAM_EQ:
    case ISAM_GE: key = p->query; break;
    case ISAM_GT: key = p->query + 1; break;
    default: report(__LINE__, "unexpected mode", EINVAL);
    }

    bool reverse = p->mode == ISAM_LAST || p->mode == ISAM_PREV;
    while (key && key <= count) {
        size_t id = user_id(index, key);
        if (published[id] < round_no ||
            (published[id] == round_no && slots[id] == p->slot)) {
            struct row want = user(id);
            CHECK(p->slot && slots[id] == p->slot);
            CHECK(!memcmp(&want, &p->row, sizeof want));
            return key;
        }

        if (p->mode == ISAM_EQ)
            break;

        key = reverse ? key - 1 : key + 1;
    }

    CHECK(!p->slot);
    return 0;
}

static void *worker(void *arg)
{
    assert(arg != NULL);

    const size_t *number = arg;
    lane = *number;
    assert(lane < WORKERS);

    struct isam_file *file = isam_file_open(env, table.name);
    CHECK(file);
    uint32_t index = lane == 4 || lane == 5 ? SECONDARY : PRIMARY;
    struct isam_cursor *cursor = NULL;
    if (lane >= 2) {
        cursor = isam_cursor_open(file, index);
        CHECK(cursor);
    }

    size_t anchor = 0;
    uint32_t state = seed;
    for (round_no = 0; round_no < count / 2; round_no++) {
        if (lane == 0 && round_no % 512 == 0)
            alarm(600);

        size_t pos = 2 * round_no + lane % 2;
        current = order[pos];
        struct read_result result = {0};
        uint64_t first = 0, second = 0;
        meet();
        if (cursor) {
            read_one(cursor, &result, anchor, &state);
        } else {
            struct row row = user(current);
            CHECK(isam_record_insert(file, &row, &slots[current]));
        }

        if (lane == 2 || lane == 3) {
            first = probe(file, current, lane == 2 ? PRIMARY : SECONDARY);
            second = probe(file, current, lane == 2 ? SECONDARY : PRIMARY);
            CHECK(!first || first == second);
            if (pos >= 2) {
                size_t prior = order[pos - 2];
                CHECK(probe(file, prior, PRIMARY) == slots[prior]);
                CHECK(probe(file, prior, SECONDARY) == slots[prior]);
            }
        }

        meet();
        if (cursor)
            anchor = check_read(&result, anchor, index);

        if (lane == 2 || lane == 3) {
            CHECK(slots[current] > 0 && slots[current] <= count);
            CHECK(!second || second == slots[current]);
            CHECK(probe(file, current, PRIMARY) == slots[current]);
            CHECK(probe(file, current, SECONDARY) == slots[current]);
        }
    }

    if (cursor)
        CHECK(isam_cursor_close(cursor));

    CHECK(isam_file_close(file));
    return NULL;
}

static bool victim(size_t id)
{
    assert(id > 0 && id <= count && round_no < 2);

    return id % 2 == round_no;
}

/* A moving name may pass the cursor. A retained primary never can. */
static void scan_changes(struct isam_file *file, bool refill)
{
    assert(file != NULL && lane >= 4 && lane < WORKERS);

    bool primary = lane < 6;
    bool reverse = lane % 2 != 0;
    struct isam_cursor *cursor = isam_cursor_open(file, primary ? PRIMARY : SECONDARY);
    CHECK(cursor);
    enum isam_mode mode = reverse ? ISAM_LAST : ISAM_FIRST;
    struct row row;
    unsigned char previous[WIDTH];
    size_t hits = 0, retained = 0;
    uint64_t slot;
    while (isam_cursor_read(cursor, &row, &slot, mode)) {
        const unsigned char *key = primary ? row.id : row.name;
        if (hits) {
            int cmp = memcmp(previous, key, WIDTH);
            CHECK(reverse ? cmp > 0 : cmp < 0);
        }

        memcpy(previous, key, WIDTH);
        mode = reverse ? ISAM_PREV : ISAM_NEXT;
        hits++;
        CHECK(hits <= 2 * count && slot && slot <= count);
        current = 0;
        for (size_t i = WIDTH - 4; i < WIDTH; i++)
            current = current * 256 + row.id[i];

        CHECK(current && current <= count);
        struct row want = user(current);
        if (!victim(current)) {
            retained++;
            CHECK(row.name[0] <= 1);
            want.name[0] = row.name[0];
        }

        CHECK(!memcmp(&row, &want, sizeof row));
        if (!refill || !victim(current))
            CHECK(slot == slots[current]);
    }

    CHECK(errno == ENOENT && hits);
    if (primary)
        CHECK(retained == count / 2);

    CHECK(isam_cursor_close(cursor));
}

static void change_rows(struct isam_file *file, bool refill)
{
    assert(file != NULL && lane < 4);

    for (size_t i = lane; i < count; i += 4) {
        if (i % 4096 == 0)
            alarm(600);

        current = order[i];
        struct row row = user(current);
        if (victim(current)) {
            if (refill) {
                CHECK(isam_record_insert(file, &row, &slots[current]));
                CHECK(slots[current] && slots[current] <= count);
            } else {
                CHECK(isam_record_delete_key(file, &row));
            }
        } else if (refill) {
            CHECK(isam_record_update(file, slots[current], &row));
        } else {
            row.name[0] = 1;
            CHECK(isam_record_update_key(file, &row));
        }
    }
}

/* All old names must be absent before any slot is reused. */
static void check_changes(struct isam_file *file, bool refill)
{
    assert(file != NULL && lane < WORKERS);

    for (size_t i = lane; i < count; i += WORKERS) {
        current = order[i];
        uint64_t slot = slots[current];
        struct row row;
        if (refill) {
            CHECK(probe(file, current, PRIMARY) == slot);
            CHECK(probe(file, current, SECONDARY) == slot);
            struct row want = user(current);
            CHECK(isam_record_get(file, slot, &row));
            CHECK(!memcmp(&row, &want, sizeof row));
            continue;
        }

        CHECK(!probe(file, current, SECONDARY));
        if (victim(current)) {
            CHECK(!probe(file, current, PRIMARY));
            CHECK(!isam_record_get(file, slot, &row) && errno == ENOENT);
        } else {
            struct row want = user(current);
            want.name[0] = 1;
            memset(&row, 0, sizeof row);
            memcpy(row.id, want.id, WIDTH);
            uint64_t found;
            CHECK(isam_record_find(file, PRIMARY, &row, &found) && found == slot);
            CHECK(!memcmp(&row, &want, sizeof row));
            memset(row.id, 0, WIDTH);
            CHECK(isam_record_find(file, SECONDARY, &row, &found) && found == slot);
            CHECK(!memcmp(&row, &want, sizeof row));
        }
    }
}

static void *crud_worker(void *arg)
{
    assert(arg != NULL);

    const size_t *number = arg;
    lane = *number;
    struct isam_file *file = isam_file_open(env, table.name);
    CHECK(file);
    for (round_no = 0; round_no < 2; round_no++) {
        for (size_t phase = 0; phase < 2; phase++) {
            bool refill = phase != 0;
            meet();
            if (lane < 4)
                change_rows(file, refill);
            else
                scan_changes(file, refill);

            meet();
            check_changes(file, refill);
        }
    }

    CHECK(isam_file_close(file));
    return NULL;
}

static void walk(struct isam_cursor *p, uint32_t index, bool reverse)
{
    assert(p != NULL && (index == PRIMARY || index == SECONDARY));

    enum isam_mode mode = reverse ? ISAM_LAST : ISAM_FIRST;
    struct row row;
    uint64_t slot;
    for (size_t i = 0; i < count; i++) {
        if (i % 1024 == 0)
            alarm(600);

        current = user_id(index, reverse ? count - i : i + 1);
        struct row want = user(current);
        CHECK(isam_cursor_read(p, &row, &slot, mode));
        CHECK(slot == slots[current] && !memcmp(&row, &want, sizeof row));
        mode = reverse ? ISAM_PREV : ISAM_NEXT;
    }

    CHECK(!isam_cursor_read(p, &row, NULL, mode) && errno == ENOENT);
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

    struct isam_cursor *cursor = isam_cursor_open(p, index);
    CHECK(cursor);
    walk(cursor, index, false);
    walk(cursor, index, true);
    CHECK(isam_cursor_close(cursor));

    for (current = 1; current <= count; current++) {
        if (current % 1024 == 1)
            alarm(600);

        CHECK(probe(p, current, index) == slots[current]);
    }
}

static void run(const char *path, void *(*task)(void *))
{
    assert(path != NULL && task != NULL);

    pthread_t threads[WORKERS];
    size_t lanes[WORKERS];
    THREAD(pthread_barrier_init(&gate, NULL, WORKERS));
    for (size_t i = 0; i < WORKERS; i++) {
        lanes[i] = i;
        THREAD(pthread_create(&threads[i], NULL, task, &lanes[i]));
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
    CHECK(argc == 3);
    char *end;
    errno = 0;
    unsigned long nrows = strtoul(argv[1], &end, 10);
    if (errno || *end || nrows < 512 || nrows > 1000000 || nrows % 2)
        report(__LINE__, "BRAVO_ROWS must be even, 512..1000000", EINVAL);

    count = nrows;
    unsigned long value = strtoul(argv[2], &end, 10);
    if (errno || argv[2][0] < '0' || argv[2][0] > '9' || *end || value > UINT32_MAX)
        report(__LINE__, "invalid MT_SEED", EINVAL);

    seed = (uint32_t)value;
    schedule();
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
    run(path, worker);
    run(path, crud_worker);
    alarm(0);

    CHECK(isam_env_close(env));
    strcpy(path + n, ".dat");
    CHECK(unlink(path) == 0);
    strcpy(path + n, ".idx");
    CHECK(unlink(path) == 0);
    CHECK(rmdir(directory) == 0);
    free(published);
    free(order);
    free(slots);
    return EXIT_SUCCESS;
}
#endif
