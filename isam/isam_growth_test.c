#include "isam_node.h"
#include "isam_bitset.h"
#include "isam_check_internal.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef CHECK_ISAM

enum { WIDTH = 240, COUNT = 640 };
struct item {
    size_t value;
    uint64_t id;
};

static struct item model[2][COUNT];
static uint32_t seed, index_id;
static size_t count, probe, visited, operation;
static enum isam_seek seek;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d seed=%" PRIu32 " index=%" PRIu32 \
            " operation=%zu count=%zu probe=%zu visited=%zu seek=%d errno=%d: %s\n", \
            __func__, __LINE__, seed, index_id, operation, count, probe, visited, \
            seek, errno, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

/* Increasing values sort by a decreasing signed little-endian
 * group, then by an increasing byte string with a long common prefix.
 */
static void make_key(size_t value, unsigned char *key)
{
    CHECK(key && value <= 2 * COUNT + 1);
    int group = 2 - (int)(value / 4);
    uint16_t bits = (uint16_t)group;
    memset(key, 0x5a, WIDTH);
    key[0] = (unsigned char)(bits & 255);
    key[1] = (unsigned char)(bits >> 8);
    key[WIDTH - 1] = (unsigned char)(value % 4);
}

static int compare(const void *a, const void *b)
{
    const struct item *x = a, *y = b;
    if (x->value != y->value)
        return x->value > y->value ? 1 : -1;

    return (x->id > y->id) - (x->id < y->id);
}

/* After each child, visited - 1 is its maximum in the model. */
static void walk(const struct isam_tree *p, uint64_t page, int level)
{
    CHECK(p && page && page < p->npages);
    unsigned char buf[4096];
    struct isam_node node;
    CHECK(isam_io_read_exact(p->ops, p->fd, (off_t)page * 4096, buf, sizeof buf));
    CHECK(isam_node_decode(p->schema, index_id, buf, sizeof buf, &node));
    CHECK(level < 0 ? node.count != 0 : node.level == level);
    if (level < 0 && count == COUNT)
        CHECK(node.level >= 2);

    for (size_t i = 0; i < node.count; i++) {
        const struct isam_node_entry *entry = &node.entries[i];
        if (node.level)
            walk(p, entry->child_id, node.level - 1);
        else
            visited++;

        CHECK(visited && visited <= count);
        struct item expected = model[index_id - 1][visited - 1];
        unsigned char key[WIDTH];
        make_key(expected.value, key);
        CHECK(!memcmp(entry->key, key, WIDTH));
        CHECK(entry->record_id == (node.level && index_id == 1 ? 0 : expected.id));
    }

    if (node.level)
        walk(p, node.final_child, node.level - 1);
}

static void lookup(const struct isam_tree *p, enum isam_seek mode, size_t pos)
{
    CHECK(p && pos <= count);
    seek = mode;
    unsigned char key[WIDTH];
    make_key(probe, key);
    uint64_t id = UINT64_MAX;
    status_t result = isam_tree_lookup(p, key, mode, &id);
    if (pos == count) {
        CHECK(!result && errno == ENOENT && id == UINT64_MAX);
    } else {
        CHECK(result && id == model[index_id - 1][pos].id);
    }
}

static void verify(const struct isam_tree *p)
{
    CHECK(p && (p->root != 0) == (count != 0));
    struct item *items = model[index_id - 1];
    qsort(items, count, sizeof *items, compare);
    visited = 0;
    if (p->root)
        walk(p, p->root, -1);

    CHECK(visited == count);

    /* Stored values are even. Also try gaps and both outer ranges. */
    size_t last = index_id == 1 ? 2 * COUNT + 1 : 15;
    size_t lo = 0;
    size_t step = count == COUNT || index_id == 2 ? 1 : 37;
    for (probe = 0; probe <= last; probe += step) {
        while (lo < count && items[lo].value < probe)
            lo++;

        size_t hi = lo;
        while (hi < count && items[hi].value == probe)
            hi++;

        lookup(p, ISAM_EQ, lo < hi ? lo : count);
        lookup(p, ISAM_GE, lo);
        lookup(p, ISAM_GT, hi);
        lookup(p, ISAM_LT, lo ? lo - 1 : count);
        lookup(p, ISAM_LE, hi ? hi - 1 : count);
    }
}

static void run(const struct isam_schema *schema, uint32_t initial)
{
    CHECK(schema);
    seed = initial;
    uint32_t state = seed;
    size_t order[COUNT];
    /* Seed zero selects index order, including ascending ID ties. */
    for (size_t i = 0; i < COUNT; i++) {
        state = state * UINT32_C(1664525) + UINT32_C(1013904223);
        size_t j = seed ? (state >> 8) % (i + 1) : i;
        order[i] = i + 1;
        if (i != j) {
            order[i] = order[j];
            order[j] = i + 1;
        }
    }

    char dir[] = "./isam-model-XXXXXX";
    char path[sizeof dir + sizeof "/data.idx"];
    CHECK(mkdtemp(dir));
    CHECK(snprintf(path, sizeof path, "%s/data.idx", dir) > 0);
    const struct isam_io_ops *ops = isam_io_posix_ops();
    CHECK(isam_idx_create(ops, path, 2 * WIDTH));
    int fd;
    CHECK(isam_io_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd));
    for (count = 1; count <= COUNT; count++) {
        size_t id = order[count - 1];
        for (index_id = 1; index_id <= 2; index_id++) {
            size_t group = seed ? id % 7 : (id - 1) * 7 / COUNT;
            probe = index_id == 1 ? 2 * id : 2 * (1 + group);
            unsigned char key[WIDTH];
            make_key(probe, key);
            CHECK(isam_tree_insert(ops, fd, schema, index_id, key, id));
            model[index_id - 1][count - 1] = (struct item){probe, id};
            if (count % 13 == 0) {
                uint64_t conflict = index_id == 1 ? COUNT + id : id;
                CHECK(!isam_tree_insert(ops, fd, schema, index_id, key, conflict));
                CHECK(errno == EEXIST);
            }
        }

        if (count % 80 && count != COUNT)
            continue;

        CHECK(isam_io_close(ops, fd));
        struct isam_idx_header h;
        uint64_t npages;
        CHECK(isam_idx_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd, &h, &npages));
        CHECK(!h.free_record_head && !h.free_page_head);
        struct isam_bitset *pages = isam_bitset_new(npages - 1);
        CHECK(pages);
        for (index_id = 1; index_id <= 2; index_id++) {
            struct isam_tree tree = {
                ops, fd, schema, index_id, npages, h.roots[index_id - 1]
            };
            CHECK(isam_tree_check(&tree, COUNT, pages));
            verify(&tree);
        }

        for (uint64_t i = 1; i < npages; i++)
            CHECK(isam_bitset_has(pages, i));

        isam_bitset_free(pages);
    }

    CHECK(isam_io_close(ops, fd));
    CHECK(isam_io_unlink(ops, path) && !rmdir(dir));
}

/* The seventeenth tied entry splits the leaf. Empty and regrow
 * that tree beside a live primary index without extending the file. */
static void regrow(const struct isam_schema *schema)
{
    const struct isam_io_ops *ops = isam_io_posix_ops();
    char dir[] = "./isam-regrow-XXXXXX";
    char path[sizeof dir + sizeof "/data.idx"];
    CHECK(mkdtemp(dir));
    CHECK(snprintf(path, sizeof path, "%s/data.idx", dir) > 0);
    CHECK(isam_idx_create(ops, path, 2 * WIDTH));
    int fd;
    CHECK(isam_io_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd));
    unsigned char key[WIDTH];
    make_key(2, key);
    CHECK(isam_tree_insert(ops, fd, schema, 1, key, 42));
    struct isam_idx_header h;
    uint64_t npages;
    CHECK(isam_idx_read_metadata(ops, fd, &h, &npages));
    uint64_t primary = h.roots[0];
    for (size_t cycle = 0; cycle < 2; cycle++) {
        for (uint64_t id = 1; id <= 17; id++)
            CHECK(isam_tree_insert(ops, fd, schema, 2, key, id));

        CHECK(isam_io_close(ops, fd));
        CHECK(isam_idx_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd, &h, &npages));
        CHECK(npages == 5 && !h.free_page_head && h.roots[0] == primary);
        struct isam_tree t = { ops, fd, schema, 2, npages, h.roots[1] };
        uint64_t found;
        CHECK(isam_tree_lookup(&t, key, ISAM_EQ, &found) && found == 1);
        CHECK(isam_tree_lookup(&t, key, ISAM_LE, &found) && found == 17);
        CHECK(isam_tree_remove(ops, fd, schema, 2, key, 17));
        CHECK(isam_idx_read_metadata(ops, fd, &h, &npages));
        CHECK(h.roots[1] && h.roots[1] != t.root && h.free_page_head);
        for (uint64_t id = 1; id <= 16; id++)
            CHECK(isam_tree_remove(ops, fd, schema, 2, key, id));

        CHECK(isam_io_close(ops, fd));
        CHECK(isam_idx_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd, &h, &npages));
        CHECK(npages == 5 && h.roots[0] == primary && !h.roots[1]);
        t = (struct isam_tree){ ops, fd, schema, 1, npages, primary };
        CHECK(isam_tree_lookup(&t, key, ISAM_EQ, &found) && found == 42);
    }

    CHECK(isam_io_close(ops, fd));
    CHECK(isam_io_unlink(ops, path) && !rmdir(dir));
}

/* Zero means absent. Each physical slot can hold either of two
 * distinct primary values. Both map into seven duplicate groups. */
enum { SLOTS = COUNT / 2 };

static size_t mixed_key(size_t value, uint32_t index)
{
    CHECK(value && value <= COUNT && (index == 1 || index == 2));
    return index == 1 ? 2 * value : 2 * (1 + value % 7);
}

static int reopen_mixed(const struct isam_schema *schema, const char *path,
    int fd, const size_t *slots)
{
    CHECK(schema && path && fd >= 0 && slots);
    index_id = 0; /* Shared dictionary and page ownership. */
    const struct isam_io_ops *ops = isam_io_posix_ops();
    CHECK(isam_io_close(ops, fd));
    struct isam_idx_header h;
    uint64_t npages;
    CHECK(isam_idx_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd, &h, &npages));

    /* Rebuild both sorted models from the live slots alone. */
    size_t n = 0;
    for (size_t i = 0; i < SLOTS; i++) {
        if (!slots[i])
            continue;

        for (uint32_t j = 1; j <= 2; j++)
            model[j - 1][n] = (struct item){ mixed_key(slots[i], j), i + 1 };

        n++;
    }

    CHECK(n == count && !h.free_record_head);
    uint64_t limit = count ? SLOTS : 0;
    struct isam_check_error error;
    struct isam_bitset *records = isam_bitset_new(limit);
    CHECK(records && isam_check_pages(ops, fd, schema, &h, npages,
        limit, records, &error));
    isam_bitset_free(records);
    for (index_id = 1; index_id <= 2; index_id++) {
        struct isam_tree t = {
            ops, fd, schema, index_id, npages, h.roots[index_id - 1]
        };
        verify(&t);
    }

    return fd;
}

static void toggle(const struct isam_schema *schema, int fd,
    size_t *slots, size_t i, size_t value)
{
    CHECK(schema && fd >= 0 && slots && i < SLOTS);
    CHECK(value == i + 1 || value == i + 1 + SLOTS);
    bool remove = slots[i] != 0;
    uint64_t id = i + 1;
    for (index_id = 1; index_id <= 2; index_id++) {
        unsigned char key[WIDTH];
        probe = mixed_key(remove ? slots[i] : value, index_id);
        make_key(probe, key);
        const struct isam_io_ops *ops = isam_io_posix_ops();
        if (remove) {
            CHECK(isam_tree_remove(ops, fd, schema, index_id, key, id));
            CHECK(!isam_tree_remove(ops, fd, schema, index_id, key, id));
            CHECK(errno == ENOENT);
        } else {
            CHECK(isam_tree_insert(ops, fd, schema, index_id, key, id));
            CHECK(!isam_tree_insert(ops, fd, schema, index_id, key, id));
            CHECK(errno == EEXIST);
        }
    }

    if (remove) {
        slots[i] = 0;
        count--;
    } else {
        slots[i] = value;
        count++;
    }
}

static void mixed(const struct isam_schema *schema, uint32_t initial)
{
    CHECK(schema);
    const struct isam_io_ops *ops = isam_io_posix_ops();
    char dir[] = "./isam-mixed-XXXXXX";
    char path[sizeof dir + sizeof "/data.idx"];
    CHECK(mkdtemp(dir));
    CHECK(snprintf(path, sizeof path, "%s/data.idx", dir) > 0);
    CHECK(isam_idx_create(ops, path, 2 * WIDTH));
    int fd;
    CHECK(isam_io_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd));

    size_t slots[SLOTS] = {0};
    seed = initial;
    uint32_t state = seed;
    count = 0;
    /* Fill, toggle random slots, drain, then refill in reverse. */
    for (operation = 0; operation < 7 * SLOTS; operation++) {
        state = state * UINT32_C(1664525) + UINT32_C(1013904223);
        size_t i = operation % SLOTS;
        if (operation >= SLOTS && operation < 5 * SLOTS)
            i = (state >> 8) % SLOTS;
        else if (operation >= 6 * SLOTS)
            i = SLOTS - 1 - i;

        bool drain = operation >= 5 * SLOTS && operation < 6 * SLOTS;
        if (!drain || slots[i])
            toggle(schema, fd, slots, i, i + 1 + (state >> 31) * SLOTS);

        if ((operation + 1) % 80 == 0)
            fd = reopen_mixed(schema, path, fd, slots);

        if (operation + 1 == 6 * SLOTS)
            CHECK(!count);

    }

    CHECK(count == SLOTS && isam_io_close(ops, fd));
    CHECK(isam_io_unlink(ops, path) && !rmdir(dir));
}

int main(void)
{
    struct isam_schema *schema = isam_schema_new(2 * WIDTH, 2 * WIDTH);
    uint32_t id;
    CHECK(schema && isam_schema_add_primary(schema, ISAM_INDEX_UNIQUE));
    CHECK(isam_schema_add_index(schema, ISAM_INDEX_DUPLICATES, &id) && id == 2);
    for (uint32_t i = 1; i <= 2; i++) {
        size_t offset = (i - 1) * WIDTH;
        CHECK(isam_schema_add_index_part(schema, i, offset, 2,
            ISAM_KEY_SINT | ISAM_KEY_LITTLE_ENDIAN | ISAM_KEY_DESCENDING));
        CHECK(isam_schema_add_index_part(schema, i, offset + 2,
            WIDTH - 2, ISAM_KEY_BYTES));
    }

    regrow(schema);
    puts("ISAM secondary root contraction and regrowth in five pages: OK");
    run(schema, 0);
    run(schema, 49);
    run(schema, UINT32_C(0xdeadbeef));
    puts("ISAM ordered and shuffled inserts, two reopened trees and five seek modes: OK");
    mixed(schema, 51);
    puts("ISAM mixed insert, delete, slot reuse and reopen: OK");
    isam_schema_free(schema);
    return EXIT_SUCCESS;
}
#endif
