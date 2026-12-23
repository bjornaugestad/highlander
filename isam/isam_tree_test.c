#include "isam_node.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef CHECK_ISAM

enum { PAGE = 4096, PAGES = 7 };
static unsigned char pages[PAGES][PAGE];
static size_t reads, fail_at, limit = PAGE;
static unsigned int target;
static enum isam_seek mode;
static uint32_t seed;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d seed=%" PRIu32 " key=%u seek=%d read=%zu " \
            "errno=%d: %s\n", __func__, __LINE__, seed, target, mode, \
            reads, errno, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static status_t read_page(void *context, int fd, off_t offset, void *dest,
    size_t len, size_t *nread)
{
    CHECK(context == NULL && fd == 3 && offset >= PAGE);
    CHECK(offset < PAGES * PAGE && len <= PAGE);
    CHECK(++reads <= 100);
    if (reads == fail_at)
        return fail(EACCES);

    size_t id = (size_t)offset / PAGE;
    size_t pos = (size_t)offset % PAGE;
    CHECK(len <= PAGE - pos);
    *nread = len < limit ? len : limit;
    memcpy(dest, pages[id] + pos, *nread);
    return success;
}

static const struct isam_io_ops io = { .read_at = read_page };
static struct isam_tree tree = { &io, 3, NULL, 1, PAGES, 1 };

static void expect(unsigned char key, enum isam_seek seek, uint64_t id,
    int error)
{
    target = key;
    mode = seek;
    reads = 0;
    uint64_t result = UINT64_MAX;
    errno = 0;
    status_t rc = isam_tree_lookup(&tree, &key, seek, &result);
    if (error) {
        CHECK(!rc && errno == error && result == UINT64_MAX);
    } else {
        CHECK(rc && result == id);
    }
}

static void encode(size_t id, const struct isam_node *node)
{
    CHECK(isam_node_encode(tree.schema, 1, node, pages[id], PAGE));
}

/* The first two leaves have different parents. Page 2 has one child.
 * The root bounds page 2, and page 3 bounds leaf 5. */
static void build(const unsigned char *keys, const uint64_t *ids, bool unique)
{
    struct isam_node node = { .count = 2 };
    for (size_t i = 0; i < 6; i += 2) {
        node.entries[0] = (struct isam_node_entry){ keys + i, ids[i], 0 };
        node.entries[1] = (struct isam_node_entry){ keys + i + 1, ids[i + 1], 0 };
        encode(4 + i / 2, &node);
    }

    node.count = 0;
    node.level = 1;
    node.final_child = 4;
    encode(2, &node);
    node.count = 1;
    node.entries[0] = (struct isam_node_entry){ keys + 3, unique ? 0 : ids[3], 5 };
    node.final_child = 6;
    encode(3, &node);
    node.level = 2;
    node.entries[0] = (struct isam_node_entry){ keys + 1, unique ? 0 : ids[1], 2 };
    node.final_child = 3;
    encode(1, &node);
}

static const enum isam_seek seeks[] = {
    ISAM_EQ, ISAM_GE, ISAM_GT, ISAM_LT, ISAM_LE
};

static void boundaries(void)
{
    const unsigned char keys[] = {10, 20, 20, 20, 20, 30};
    const uint64_t ids[] = {8, 2, 5, 9, 12, 4};
    const unsigned char expected[][5] = {
        {0, 8, 8, 0, 0}, {8, 8, 2, 0, 8}, {0, 2, 2, 8, 8},
        {2, 2, 4, 8, 12}, {0, 4, 4, 12, 12}, {4, 4, 0, 12, 4},
        {0, 0, 0, 4, 4}
    };
    build(keys, ids, false);
    for (size_t i = 0; i < 7; i++) {
        for (size_t j = 0; j < 5; j++) {
            uint64_t id = expected[i][j];
            expect((unsigned char)(5 * (i + 1)), seeks[j], id, id ? 0 : ENOENT);
        }
    }

    tree.root = 0;
    for (size_t j = 0; j < 5; j++) {
        expect(20, seeks[j], 0, ENOENT);
        CHECK(reads == 0);
    }

    tree.root = 4;
    expect(20, ISAM_EQ, 2, 0);
    CHECK(reads == 1);
    expect(20, ISAM_GT, 0, ENOENT);
    tree.root = 1;
    /* A matching separator cannot substitute for a leaf match. */
    pages[4][16 + 9] = 19;
    expect(20, ISAM_EQ, 0, ENOENT);
}

static void failures(void)
{
    const unsigned char keys[] = {10, 20, 30, 40, 50, 60};
    const uint64_t ids[] = {1, 2, 3, 4, 5, 6};
    build(keys, ids, true);
    expect(25, ISAM_LT, 2, 0);
    CHECK(reads == 5);
    for (fail_at = 1; fail_at <= 5; fail_at++)
        expect(25, ISAM_LT, 0, EACCES);

    fail_at = 0;
    limit = 777;
    expect(20, ISAM_LE, 2, 0);
    CHECK(reads == 30);
    limit = 0;
    expect(20, ISAM_EQ, 0, EIO);
    limit = PAGE;
    expect(45, ISAM_LT, 4, 0);
    CHECK(reads == 4);
    tree.npages = UINT64_MAX;
    tree.root = UINT64_MAX - 1;
    expect(20, ISAM_EQ, 0, EOVERFLOW);
    CHECK(reads == 0);
    tree.npages = PAGES;
    tree.root = UINT64_MAX;
    expect(20, ISAM_EQ, 0, EIO);
    CHECK(reads == 0);
    tree.root = 2;
    expect(20, ISAM_EQ, 0, EIO);
    tree.root = 1;
    /* Selected child outside the file, cycle, skipped level. */
    pages[1][8] = PAGES;
    expect(30, ISAM_EQ, 0, EIO);
    CHECK(reads == 1);
    pages[1][8] = 1;
    expect(30, ISAM_EQ, 0, EIO);
    pages[1][8] = 5;
    expect(30, ISAM_EQ, 0, EIO);
    pages[1][8] = 3;
    pages[5][6] = 2;
    expect(30, ISAM_EQ, 0, EIO);
    pages[5][6] = 1;
    pages[5][16] = 41;
    expect(30, ISAM_EQ, 0, EIO);
    pages[5][16] = 30;
    pages[4][PAGE - 1] = 1;
    expect(25, ISAM_LT, 0, EIO);
    expect(25, ISAM_GE, 3, 0);
}

/* Generate ordered runs, then scan all six records independently. */
static void model(bool descending)
{
    const uint64_t ids[] = {2, 4, 7, 19, 50, 90};
    uint32_t state = 47;
    for (size_t trial = 0; trial < 64; trial++) {
        unsigned char keys[6];
        unsigned char value = 4;
        seed = state;
        for (size_t i = 0; i < 6; i++) {
            state = state * UINT32_C(1664525) + UINT32_C(1013904223);
            if (trial && (state >> 31))
                value += 2;

            keys[i] = descending ? (unsigned char)(18 - value) : value;
        }

        build(keys, ids, false);
        for (unsigned char key = 3; key <= 15; key++) {
            uint64_t result[5] = {0};
            for (size_t i = 0; i < 6; i++) {
                int cmp = descending ? key - keys[i] : keys[i] - key;
                if (!cmp && !result[0])
                    result[0] = ids[i];

                if (cmp >= 0 && !result[1])
                    result[1] = ids[i];

                if (cmp > 0 && !result[2])
                    result[2] = ids[i];

                if (cmp < 0)
                    result[3] = ids[i];

                if (cmp <= 0)
                    result[4] = ids[i];
            }

            for (size_t j = 0; j < 5; j++)
                expect(key, seeks[j], result[j], result[j] ? 0 : ENOENT);
        }
    }
}

int main(void)
{
    for (size_t i = 0; i < 3; i++) {
        struct isam_schema *s = isam_schema_new(1, 1);
        CHECK(s != NULL);
        CHECK(isam_schema_add_primary(s,
            i == 2 ? ISAM_INDEX_UNIQUE : ISAM_INDEX_DUPLICATES));
        CHECK(isam_schema_add_index_part(s, 1, 0, 1,
            ISAM_KEY_BYTES | (i == 1 ? ISAM_KEY_DESCENDING : 0)));
        tree.schema = s;
        if (!i)
            boundaries();

        if (i == 2)
            failures();
        else
            model(i == 1);

        isam_schema_free(s);
    }

    struct isam_schema *wide = isam_schema_new(241, 241);
    CHECK(wide != NULL && isam_schema_add_primary(wide, ISAM_INDEX_UNIQUE));
    CHECK(isam_schema_add_index_part(wide, 1, 0, 241, ISAM_KEY_BYTES));
    tree.schema = wide;
    unsigned char key[241] = {0};
    uint64_t id = 42;
    CHECK(!isam_tree_lookup(&tree, key, ISAM_EQ, &id) && errno == E2BIG);
    CHECK(id == 42);
    isam_schema_free(wide);

    puts("ISAM tree lookup, boundaries, predecessor and read failures: OK");
    return EXIT_SUCCESS;
}
#endif
