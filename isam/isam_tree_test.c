#include "isam_node.h"
#include "isam_check_internal.h"
#include "isam_bitset.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef CHECK_ISAM

enum { PAGE = 4096, PAGES = 9 };
static unsigned char pages[PAGES][PAGE];
static size_t reads, fail_at, limit = PAGE;
static size_t stop, calls;
static unsigned int target;
static enum isam_seek mode;
static uint32_t seed;
static uint64_t inserting;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d seed=%" PRIu32 " key=%u seek=%d read=%zu " \
            "fault=%zu insert_id=%" PRIu64 " errno=%d: %s\n", __func__, __LINE__, \
            seed, target, mode, reads, stop, inserting, errno, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static status_t read_page(void *context, int fd, off_t offset, void *dest,
    size_t len, size_t *nread)
{
    CHECK(context == NULL && fd == 3 && offset >= 0);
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

static size_t writes, fail_write, write_limit = PAGE, written_page, second_page;
static size_t trace[8];
static bool retiring;

static status_t write_page(void *context, int fd, off_t offset,
    const void *src, size_t len, size_t *nwritten)
{
    CHECK(context == NULL && fd == 3 && offset >= (retiring ? 0 : PAGE));
    if (offset == PAGES * PAGE)
        return fail(ENOSPC);

    CHECK(offset < PAGES * PAGE && len <= PAGE);
    size_t id = (size_t)offset / PAGE;
    size_t pos = (size_t)offset % PAGE;
    CHECK(len <= PAGE - pos);
    if (retiring) {
        CHECK(writes < sizeof trace / sizeof trace[0]);
        trace[writes] = id;
    } else {
        CHECK(!writes || written_page == id || second_page == id);
    }

    written_page = id;
    writes++;
    if (writes == fail_write)
        return fail(EROFS);

    *nwritten = len < write_limit ? len : write_limit;
    memcpy(pages[id] + pos, src, *nwritten);
    return success;
}

static status_t file_size(void *context, int fd, off_t *size)
{
    CHECK(!context && fd == 3 && size);
    *size = PAGE * PAGES;
    return success;
}

static const struct isam_io_ops io = {
    .read_at = read_page, .write_at = write_page, .get_size = file_size
};
static struct isam_tree tree = { &io, 3, NULL, 1, PAGES, 7 };

static void expect(unsigned char key, enum isam_seek seek, uint64_t id,
    int error)
{
    target = key;
    mode = seek;
    inserting = 0;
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

/* The first two leaves have different parents. Page 8 has one child.
 * The root bounds page 8, and page 3 bounds leaf 5. */
static void build(const unsigned char *keys, const uint64_t *ids, bool unique)
{
    memset(pages[1], 0, PAGE);
    memset(pages[2], 0, PAGE);
    pages[1][0] = 3;
    pages[2][0] = 1;
    struct isam_node node = { .count = 2 };
    for (size_t i = 0; i < 6; i += 2) {
        node.entries[0] = (struct isam_node_entry){ keys + i, ids[i], 0 };
        node.entries[1] = (struct isam_node_entry){ keys + i + 1, ids[i + 1], 0 };
        encode(4 + i / 2, &node);
    }

    node.count = 0;
    node.level = 1;
    node.final_child = 4;
    encode(8, &node);
    node.count = 1;
    node.entries[0] = (struct isam_node_entry){ keys + 3, unique ? 0 : ids[3], 5 };
    node.final_child = 6;
    encode(3, &node);
    node.level = 2;
    node.entries[0] = (struct isam_node_entry){ keys + 1, unique ? 0 : ids[1], 8 };
    node.final_child = 3;
    encode(7, &node);
}

static const enum isam_seek seeks[] = {
    ISAM_SEEK_EQ, ISAM_SEEK_GE, ISAM_SEEK_GT, ISAM_SEEK_LT, ISAM_SEEK_LE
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
    expect(20, ISAM_SEEK_EQ, 2, 0);
    CHECK(reads == 1);
    expect(20, ISAM_SEEK_GT, 0, ENOENT);
    tree.root = 7;
    /* A matching separator cannot substitute for a leaf match. */
    pages[4][16 + 9] = 19;
    expect(20, ISAM_SEEK_EQ, 0, ENOENT);
}

static void failures(void)
{
    const unsigned char keys[] = {10, 20, 30, 40, 50, 60};
    const uint64_t ids[] = {1, 2, 3, 4, 5, 6};
    build(keys, ids, true);
    expect(25, ISAM_SEEK_LT, 2, 0);
    CHECK(reads == 5);
    for (fail_at = 1; fail_at <= 5; fail_at++)
        expect(25, ISAM_SEEK_LT, 0, EACCES);

    fail_at = 0;
    limit = 777;
    expect(20, ISAM_SEEK_LE, 2, 0);
    CHECK(reads == 30);
    limit = 0;
    expect(20, ISAM_SEEK_EQ, 0, EIO);
    limit = PAGE;
    expect(45, ISAM_SEEK_LT, 4, 0);
    CHECK(reads == 4);
    tree.npages = UINT64_MAX;
    tree.root = UINT64_MAX - 1;
    expect(20, ISAM_SEEK_EQ, 0, EOVERFLOW);
    CHECK(reads == 0);
    tree.npages = PAGES;
    tree.root = UINT64_MAX;
    expect(20, ISAM_SEEK_EQ, 0, EIO);
    CHECK(reads == 0);
    tree.root = 8;
    expect(20, ISAM_SEEK_EQ, 0, EIO);
    tree.root = 7;
    /* Selected child outside the file, cycle, skipped level. */
    pages[7][8] = PAGES;
    expect(30, ISAM_SEEK_EQ, 0, EIO);
    CHECK(reads == 1);
    pages[7][8] = 7;
    expect(30, ISAM_SEEK_EQ, 0, EIO);
    pages[7][8] = 5;
    expect(30, ISAM_SEEK_EQ, 0, EIO);
    pages[7][8] = 3;
    pages[5][6] = 2;
    expect(30, ISAM_SEEK_EQ, 0, EIO);
    pages[5][6] = 1;
    pages[5][16] = 41;
    expect(30, ISAM_SEEK_EQ, 0, EIO);
    pages[5][16] = 30;
    pages[4][PAGE - 1] = 1;
    expect(25, ISAM_SEEK_LT, 0, EIO);
    expect(25, ISAM_SEEK_GE, 3, 0);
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

static unsigned char before[PAGES][PAGE];

static void insert(unsigned char key, uint64_t id, int error)
{
    target = key;
    reads = writes = 0;
    inserting = id;
    struct isam_idx_header h = { .record_len = 1, .roots = {tree.root} };
    CHECK(isam_idx_header_encode(pages[0], PAGE, &h));
    memcpy(before, pages, sizeof pages);
    errno = 0;
    status_t rc = isam_tree_insert(&io, 3, tree.schema, 1, &key, id);
    if (error) {
        CHECK(!rc && errno == error);
    } else {
        CHECK(rc && writes > 0);
    }

    for (size_t i = 0; i < PAGES; i++) {
        if (!writes || i != written_page)
            CHECK(!memcmp(before[i], pages[i], PAGE));
    }
}

struct item {
    int rank;
    uint64_t id;
};

static int compare(const void *a, const void *b)
{
    const struct item *x = a, *y = b;
    if (x->rank != y->rank)
        return x->rank - y->rank;

    return (x->id > y->id) - (x->id < y->id);
}

static void insert_model(bool descending)
{
    struct item items[166] = {
        {10, 1}, {20, 101}, {20, 103}, {20, 201}, {20, 203}, {30, 205}
    };
    unsigned char keys[6];
    uint64_t ids[6];
    for (size_t i = 0; i < 6; i++) {
        keys[i] = (unsigned char)(descending ? 40 - items[i].rank : items[i].rank);
        ids[i] = items[i].id;
    }

    build(keys, ids, false);
    insert(20, 101, EEXIST);
    CHECK(!writes);
    insert(20, 201, EEXIST);
    CHECK(!writes);
    uint32_t state = 48;
    size_t count = 6;
    for (uint64_t id = 320; id; id -= 2) {
        seed = state;
        state = state * UINT32_C(1664525) + UINT32_C(1013904223);
        int rank = id % 4 ? 20 : (int)((state >> 16) % 41);
        unsigned char key = (unsigned char)(descending ? 40 - rank : rank);
        insert(key, id, 0);
        CHECK(reads == 4 && writes == 1);
        items[count++] = (struct item){ rank, id };
        qsort(items, count, sizeof items[0], compare);

        size_t n = 0;
        for (size_t page = 4; page <= 6; page++) {
            struct isam_node leaf;
            CHECK(isam_node_decode(tree.schema, 1, pages[page], PAGE, &leaf));
            CHECK(!leaf.level && leaf.count <= count - n);
            for (size_t i = 0; i < leaf.count; i++, n++) {
                int value = leaf.entries[i].key[0];
                CHECK((descending ? 40 - value : value) == items[n].rank);
                CHECK(leaf.entries[i].record_id == items[n].id);
            }

            if (page < 6)
                CHECK(items[n - 1].id == (page == 4 ? 101 : 201));
        }

        CHECK(n == count);
        size_t first = 0;
        while (first < count && items[first].rank != rank)
            first++;

        CHECK(first < count);
        expect(key, ISAM_SEEK_EQ, items[first].id, 0);
    }
}

static void full_leaf(void)
{
    const unsigned char key = 20;
    struct isam_node leaf = { .count = 452 };
    for (size_t i = 0; i < leaf.count; i++)
        leaf.entries[i] = (struct isam_node_entry){ &key, i + 2, 0 };

    encode(4, &leaf);
    tree.root = 4;
    insert(key, 1, 0);
    CHECK(reads == 2 && writes == 1 && written_page == 4);
    insert(key, 453, EEXIST);
    CHECK(!writes);
    insert(key, 454, ENOSPC);
    CHECK(!writes);
    expect(key, ISAM_SEEK_EQ, 1, 0);
    expect(key, ISAM_SEEK_LE, 453, 0);
    tree.root = 7;
}

static void insert_failures(void)
{
    const unsigned char keys[] = {10, 20, 30, 40, 50, 60};
    const uint64_t ids[] = {1, 2, 3, 4, 5, 6};
    build(keys, ids, true);
    /* Reject a valid dictionary for a different record length
     * before reading a node or allocating a root. */
    const struct isam_idx_header other = { .record_len = 2 };
    CHECK(isam_idx_header_encode(pages[0], PAGE, &other));
    reads = writes = 0;
    CHECK(!isam_tree_insert(&io, 3, tree.schema, 1, keys, 7) && errno == EIO);
    CHECK(reads == 1 && !writes);

    tree.root = 0;
    insert(25, 7, ENOSPC);
    CHECK(reads && !writes);
    tree.root = 7;
    insert(20, 7, EEXIST);
    CHECK(!writes);
    for (fail_at = 1; fail_at <= 4; fail_at++) {
        insert(25, 7, EACCES);
        CHECK(!writes);
    }

    fail_at = 0;
    pages[5][16] = 41;
    insert(25, 7, EIO);
    CHECK(!writes);
    pages[5][16] = 30;
    pages[7][8] = 7;
    insert(25, 7, EIO);
    CHECK(!writes);
    pages[7][8] = 3;
    fail_write = 1;
    insert(25, 7, EROFS);
    CHECK(writes == 1 && !memcmp(before, pages, sizeof pages));
    fail_write = 0;
    write_limit = 0;
    insert(25, 7, EIO);
    CHECK(writes == 1 && !memcmp(before, pages, sizeof pages));
    write_limit = 8;
    fail_write = 2;
    insert(25, 7, EROFS);
    CHECK(writes == 2 && written_page == 5 && pages[5][4] == 3);
    CHECK(!memcmp(before[5] + 8, pages[5] + 8, PAGE - 8));
    build(keys, ids, true);
    fail_write = 0;
    limit = write_limit = 777;
    insert(25, 7, 0);
    CHECK(reads == 24 && writes == 6 && written_page == 5);
    limit = write_limit = PAGE;
    expect(25, ISAM_SEEK_EQ, 7, 0);
    insert(70, 8, 0);
    CHECK(written_page == 6);
    expect(70, ISAM_SEEK_EQ, 8, 0);
}

/* A dictionary and a hand-built tree, without a data file. */
static void reopen_insert(void)
{
    const unsigned char keys[] = {10, 20, 30, 40, 50, 60};
    const uint64_t ids[] = {1, 2, 3, 4, 5, 6};
    build(keys, ids, true);
    struct isam_idx_header h = { .record_len = 1, .roots = {7} };
    CHECK(isam_idx_header_encode(pages[0], PAGE, &h));
    char path[] = "./isam-tree-XXXXXX";
    struct isam_tree file = tree;
    file.ops = isam_io_posix_ops();
    file.fd = mkstemp(path);
    CHECK(file.fd >= 0);
    CHECK(isam_io_write_exact(file.ops, file.fd, 0, pages, sizeof pages));
    const unsigned char key = 15;
    CHECK(isam_tree_insert(file.ops, file.fd, file.schema, 1, &key, 9));
    CHECK(isam_tree_remove(file.ops, file.fd, file.schema, 1, keys + 1, 2));
    CHECK(isam_io_close(file.ops, file.fd));
    CHECK(isam_io_open(file.ops, path, ISAM_IO_OPEN_READONLY, &file.fd));
    uint64_t id;
    CHECK(isam_tree_lookup(&file, &key, ISAM_SEEK_EQ, &id) && id == 9);
    CHECK(!isam_tree_lookup(&file, keys + 1, ISAM_SEEK_EQ, &id) && errno == ENOENT);
    struct isam_bitset *set = isam_bitset_new(PAGES - 1);
    CHECK(set != NULL && isam_tree_check(&file, 9, set));
    isam_bitset_free(set);
    CHECK(isam_io_close(file.ops, file.fd));
    CHECK(isam_io_unlink(file.ops, path));
}

static void check_tree(uint64_t nslots, uint64_t claimed, int error)
{
    struct isam_bitset *set = isam_bitset_new(tree.npages - 1);
    CHECK(set != NULL);
    if (claimed)
        CHECK(isam_bitset_mark(set, claimed));

    reads = writes = 0;
    errno = 0;
    status_t rc = isam_tree_check(&tree, nslots, set);
    CHECK(writes == 0);
    if (error) {
        CHECK(!rc && errno == error);
    } else {
        CHECK(rc);
        for (size_t i = 3; i < PAGES; i++)
            CHECK(isam_bitset_has(set, i) == (tree.root == 7 || tree.root == i));
    }

    isam_bitset_free(set);
}

static void delete_entry(unsigned char key, uint64_t id, int error,
    size_t leaf, size_t parent)
{
    target = key;
    reads = writes = 0;
    second_page = parent;
    struct isam_idx_header h = { .record_len = 1, .roots = {tree.root} };
    CHECK(isam_idx_header_encode(pages[0], PAGE, &h));
    memcpy(before, pages, sizeof pages);
    errno = 0;
    status_t rc = isam_tree_remove(&io, 3, tree.schema, 1, &key, id);
    second_page = 0;
    if (error) {
        CHECK(!rc && errno == error);
    } else {
        CHECK(rc);
        size_t chunks = (PAGE + write_limit - 1) / write_limit;
        CHECK(writes == chunks * (parent ? 2 : 1));
        CHECK(written_page == (parent ? parent : leaf));
    }

    for (size_t i = 0; i < PAGES; i++) {
        bool changed = (leaf && i == leaf) || (parent && i == parent && !error);
        CHECK((memcmp(pages[i], before[i], PAGE) != 0) == changed);
    }
}

static void check_ownership(const struct isam_io_ops *ops, int fd, uint64_t root)
{
    struct isam_idx_header h;
    uint64_t npages;
    struct isam_check_error error;
    uint64_t slots = root ? 12 : 0;
    struct isam_bitset *records = isam_bitset_new(slots);
    CHECK(records && isam_idx_read_metadata(ops, fd, &h, &npages));
    CHECK(h.roots[0] == root);
    CHECK(isam_check_pages(ops, fd, -1, tree.schema, &h, npages, slots, records, &error));
    isam_bitset_free(records);
}

/* The first write detaches the leaf. Repair any higher bound before
 * overwriting the retired page and publishing the free page ID. */
static void retire(unsigned char key, uint64_t id, size_t leaf,
    size_t parent, size_t ancestor)
{
    target = key;
    size_t n = ancestor ? 2 : 1;
    retiring = true;
    reads = writes = 0;
    fail_at = 5; /* Reread the surviving branch before detaching. */
    CHECK(!isam_tree_remove(&io, 3, tree.schema, 1, &key, id));
    CHECK(errno == EACCES && !writes);
    fail_at = 0;
    memcpy(before, pages, sizeof pages);
    for (fail_write = 1; fail_write <= n + 1; fail_write++) {
        reads = writes = 0;
        CHECK(!isam_tree_remove(&io, 3, tree.schema, 1, &key, id));
        CHECK(errno == EROFS && writes == fail_write);
        CHECK(!memcmp(before[0], pages[0], PAGE));
        CHECK(!memcmp(before[leaf], pages[leaf], PAGE));
        memcpy(pages, before, sizeof pages);
    }

    reads = writes = fail_write = 0;
    CHECK(isam_tree_remove(&io, 3, tree.schema, 1, &key, id));
    CHECK(writes == n + 2 && trace[0] == parent);
    if (ancestor)
        CHECK(trace[1] == ancestor);

    CHECK(trace[n] == leaf && trace[n + 1] == 2);
    CHECK(pages[leaf][0] == 2);
    for (size_t i = 1; i < PAGE; i++)
        CHECK(!pages[leaf][i]);

    check_ownership(&io, 3, 7);
    retiring = false;
}

/* The survivor is page 3 (an internal node) or zero (last pair).
 * A failed publication must leave all old pages intact. */
static void replace_root(unsigned char key, uint64_t id, uint64_t expected)
{
    target = key;
    retiring = true;
    memcpy(before, pages, sizeof pages);
    if (expected) {
        pages[3][8] = 4; /* Surviving root still references the retiring leaf. */
        reads = writes = 0;
        CHECK(!isam_tree_remove(&io, 3, tree.schema, 1, &key, id));
        CHECK(errno == EIO && !writes);
        memcpy(pages, before, sizeof pages);

        pages[3][7] = 2; /* Wrong level in the surviving subtree. */
        reads = writes = 0;
        CHECK(!isam_tree_remove(&io, 3, tree.schema, 1, &key, id));
        CHECK(errno == EIO && !writes);
        memcpy(pages, before, sizeof pages);
    }

    reads = writes = 0;
    fail_write = 1;
    CHECK(!isam_tree_remove(&io, 3, tree.schema, 1, &key, id));
    CHECK(errno == EROFS && writes == 1 && trace[0] == 0);
    CHECK(!memcmp(pages, before, sizeof pages));
    size_t nreads = reads;
    fail_write = 0;
    for (fail_at = 1; fail_at <= nreads; fail_at++) {
        reads = writes = 0;
        CHECK(!isam_tree_remove(&io, 3, tree.schema, 1, &key, id));
        CHECK(errno == EACCES && !writes && !memcmp(pages, before, sizeof pages));
    }

    reads = writes = fail_at = 0;
    fail_write = 2;
    CHECK(!isam_tree_remove(&io, 3, tree.schema, 1, &key, id));
    CHECK(errno == EROFS && writes == 2 && trace[0] == 0);
    struct isam_idx_header h;
    CHECK(isam_idx_header_decode(pages[0], PAGE, &h));
    CHECK(h.roots[0] == expected && !pages[2][4]);
    CHECK(!memcmp(pages + 1, before + 1, sizeof pages - PAGE));
    memcpy(pages, before, sizeof pages);

    reads = writes = fail_write = 0;
    CHECK(isam_tree_remove(&io, 3, tree.schema, 1, &key, id));
    CHECK(trace[0] == 0 && trace[1] == tree.root);
    CHECK(isam_idx_header_decode(pages[0], PAGE, &h));
    CHECK(h.roots[0] == expected && pages[2][16] == tree.root);
    if (expected) {
        CHECK(!memcmp(before[3], pages[3], PAGE));
        check_ownership(&io, 3, expected);
    } else {
        CHECK(pages[4][0] == 2);
        for (size_t i = 1; i < PAGE; i++)
            CHECK(!pages[4][i]);
    }

    retiring = false;
}

static void move_middle_leaf(const unsigned char *keys, const uint64_t *ids, bool unique)
{
    CHECK(keys && ids);
    struct isam_node branch = {
        .level = 1, .count = 1, .final_child = 5,
        .entries = { { keys + 1, unique ? 0 : ids[1], 4 } }
    };
    encode(8, &branch);
    branch.level = 2;
    branch.entries[0] = (struct isam_node_entry){ keys + 3, unique ? 0 : ids[3], 8 };
    branch.final_child = 3;
    encode(7, &branch);
    branch.level = 1;
    branch.count = 0;
    branch.final_child = 6;
    encode(3, &branch);
}

static void deletions(bool unique, bool descending)
{
    const unsigned char asc[] = {10, 20, 30, 40, 50, 60};
    const unsigned char ties[] = {10, 20, 20, 20, 20, 30};
    const unsigned char desc[] = {30, 20, 20, 20, 20, 10};
    const uint64_t ids[] = {8, 2, 5, 9, 12, 4};
    const unsigned char *keys = unique ? asc : descending ? desc : ties;
    tree.root = 7;
    for (size_t i = 0; i < 6; i++) {
        build(keys, ids, unique);
        size_t leaf = 4 + i / 2;
        size_t parent = i == 1 ? 7 : i == 3 ? 3 : 0;
        delete_entry(keys[i], ids[i], 0, leaf, parent);
        CHECK(reads == 4);
        check_tree(12, 0, 0);
        struct isam_node node;
        CHECK(isam_node_decode(tree.schema, 1, pages[leaf], PAGE, &node));
        CHECK(node.count == 1 && node.entries[0].record_id == ids[i ^ 1]);
        CHECK(*node.entries[0].key == keys[i ^ 1]);
        if (parent) {
            CHECK(isam_node_decode(tree.schema, 1, pages[parent], PAGE, &node));
            CHECK(*node.entries[0].key == keys[i - 1]);
            CHECK(node.entries[0].record_id == (unique ? 0 : ids[i - 1]));
        }

        if (unique)
            expect(keys[i], ISAM_SEEK_EQ, 0, ENOENT);
        else
            expect(20, ISAM_SEEK_EQ, i == 1 ? 5 : 2, 0);

        delete_entry(keys[i], ids[i], ENOENT, 0, 0);
        CHECK(!writes);
        if (i < 2) {
            replace_root(keys[i ^ 1], ids[i ^ 1], 3);
        } else {
            if (leaf == 5) {
                pages[3][8] = 5; /* Two links to the retiring child. */
                delete_entry(keys[i ^ 1], ids[i ^ 1], EIO, 0, 0);
                CHECK(!writes);
                pages[3][8] = 6;
            }

            retire(keys[i ^ 1], ids[i ^ 1], leaf, 3, 0);
        }
    }

    /* Move leaf 5 under page 8. Both root and parent now bound
     * the path to leaf 4. Only the deeper bound may change. */
    build(keys, ids, unique);
    move_middle_leaf(keys, ids, unique);
    check_tree(12, 0, 0);
    delete_entry(keys[1], ids[1], 0, 4, 8);
    check_tree(12, 0, 0);
    delete_entry(keys[3], ids[3], 0, 5, 7);
    check_tree(12, 0, 0);
    retire(keys[2], ids[2], 5, 8, 7);

    build(keys, ids, unique);
    delete_entry(keys[1], 99, ENOENT, 0, 0);
    CHECK(!writes);
    tree.root = 0;
    delete_entry(keys[1], ids[1], ENOENT, 0, 0);
    CHECK(reads == 1 && !writes);
    tree.root = 4;
    delete_entry(keys[1], ids[1], 0, 4, 0);
    check_tree(12, 0, 0);
    replace_root(keys[0], ids[0], 0);
    tree.root = 7;

    build(keys, ids, unique);
    /* A loose separator still routes this pair to the correct leaf. */
    pages[7][unique ? 16 : 17]++;
    delete_entry(keys[1], ids[1], EIO, 0, 0);
    CHECK(!writes);
    build(keys, ids, unique);
    for (fail_at = 1; fail_at <= 4; fail_at++) {
        delete_entry(keys[1], ids[1], EACCES, 0, 0);
        CHECK(!writes);
    }

    fail_at = 0;
    fail_write = 1;
    delete_entry(keys[1], ids[1], EROFS, 0, 0);
    CHECK(writes == 1);
    fail_write = 2;
    delete_entry(keys[1], ids[1], EROFS, 4, 7);
    CHECK(writes == 2);
    check_tree(12, 0, EIO);
    fail_write = 0;
    build(keys, ids, unique);
    limit = write_limit = 777;
    delete_entry(keys[1], ids[1], 0, 4, 7);
    limit = write_limit = PAGE;
    check_tree(12, 0, 0);
}

static void validate(bool unique, bool descending)
{
    const unsigned char asc[] = {10, 20, 30, 40, 50, 60};
    const unsigned char ties[] = {10, 20, 20, 20, 20, 30};
    const unsigned char desc[] = {30, 20, 20, 20, 20, 10};
    const uint64_t ids[] = {8, 2, 5, 9, 12, 4};
    const unsigned char *keys = unique ? asc : descending ? desc : ties;
    build(keys, ids, unique);
    tree.root = 0;
    check_tree(0, 0, 0);
    CHECK(!reads);
    tree.root = 4;
    check_tree(8, 0, 0);
    tree.root = 8; /* A single child is legal only below the root. */
    check_tree(12, 0, EIO);
    tree.root = 7;
    check_tree(12, 0, 0);
    size_t count = reads;
    CHECK(count >= PAGES - 3);
    for (fail_at = 1; fail_at <= count; fail_at++) {
        check_tree(12, 0, EACCES);
        CHECK(reads == fail_at);
    }

    fail_at = 0;
    limit = 777;
    check_tree(12, 0, 0);
    limit = 0;
    check_tree(12, 0, EIO);
    limit = PAGE;
    check_tree(11, 0, EIO);
    check_tree(12, 6, EIO);
    pages[3][8] = 5; /* Shared leaf. */
    check_tree(12, 0, EIO);
    pages[3][8] = 7; /* Cycle. */
    check_tree(12, 0, EIO);
    pages[3][8] = PAGES;
    check_tree(12, 0, EIO);
    pages[3][8] = 6;
    pages[7][7] = 3;
    check_tree(12, 0, EIO);
    pages[7][7] = 2;
    pages[7][16]++; /* Loose bound, still routes existing unique keys. */
    check_tree(12, 0, EIO);
    pages[7][16]--;
    if (!unique) {
        pages[3][17]++; /* Correct key, wrong maximum ID. */
        check_tree(12, 0, EIO);
        pages[3][17]--;
    }

    /* Each leaf remains sorted. Only the cross-parent boundary fails. */
    pages[5][16] = 20;
    pages[5][17] = 2;
    check_tree(12, 0, EIO);
    build(keys, ids, unique);
    pages[6][PAGE - 1] = 1;
    check_tree(12, 0, EIO);
    build(keys, ids, unique);
}

/* Three chains of single children below a two-bound root. Remove
 * the middle chain, keeping both surviving leaves at depth 255. */
static void deep_removal(void)
{
    const struct isam_io_ops *ops = isam_io_posix_ops();
    char path[] = "./isam-deep-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    const unsigned char keys[] = {10, 20, 30};
    enum { DEPTH = UINT8_MAX };
    struct isam_idx_header h = { .record_len = 1, .roots = {3} };
    unsigned char buf[PAGE];
    CHECK(isam_idx_header_encode(buf, PAGE, &h));
    CHECK(isam_io_write_exact(ops, fd, 0, buf, PAGE));
    unsigned char top[PAGE] = {3};
    CHECK(isam_io_write_exact(ops, fd, PAGE, top, PAGE));
    top[0] = 1;
    CHECK(isam_io_write_exact(ops, fd, 2 * PAGE, top, PAGE));
    struct isam_node node = {
        .level = DEPTH, .count = 2, .final_child = 4 + 2 * DEPTH,
        .entries = { { keys, 0, 4 }, { keys + 1, 0, 4 + DEPTH } }
    };
    CHECK(isam_node_encode(tree.schema, 1, &node, buf, PAGE));
    CHECK(isam_io_write_exact(ops, fd, 3 * PAGE, buf, PAGE));
    for (size_t i = 0; i < 3; i++) {
        for (size_t j = 0; j < DEPTH; j++) {
            size_t page = 4 + i * DEPTH + j;
            node.level = (uint8_t)(DEPTH - 1 - j);
            node.count = node.level ? 0 : 1;
            node.final_child = node.level ? page + 1 : 0;
            node.entries[0] = (struct isam_node_entry){ keys + i, i + 1, 0 };
            CHECK(isam_node_encode(tree.schema, 1, &node, buf, PAGE));
            CHECK(isam_io_write_exact(ops, fd, (off_t)page * PAGE, buf, PAGE));
        }
    }

    CHECK(isam_tree_remove(ops, fd, tree.schema, 1, keys + 1, 2));
    CHECK(isam_io_close(ops, fd));
    CHECK(isam_io_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd));
    check_ownership(ops, fd, 3);
    struct isam_tree t = { ops, fd, tree.schema, 1, 4 + 3 * DEPTH, 3 };
    uint64_t id;
    CHECK(!isam_tree_lookup(&t, keys + 1, ISAM_SEEK_EQ, &id) && errno == ENOENT);
    CHECK(isam_tree_lookup(&t, keys + 1, ISAM_SEEK_LT, &id) && id == 1);
    CHECK(isam_tree_lookup(&t, keys + 1, ISAM_SEEK_GT, &id) && id == 3);
    /* The two chains now share only the root. Removing the right
     * one must promote the left leaf directly, skipping 254 nodes. */
    CHECK(isam_tree_remove(ops, fd, tree.schema, 1, keys + 2, 3));
    CHECK(isam_io_close(ops, fd));
    CHECK(isam_idx_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd, &h, &t.npages));
    t.fd = fd;
    t.root = h.roots[0];
    CHECK(t.npages == 4 + 3 * DEPTH && t.root == 3 + DEPTH);
    check_ownership(ops, fd, t.root);
    CHECK(isam_tree_lookup(&t, keys, ISAM_SEEK_EQ, &id) && id == 1);

    CHECK(isam_tree_remove(ops, fd, tree.schema, 1, keys, 1));
    CHECK(isam_io_close(ops, fd));
    CHECK(isam_idx_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd, &h, &t.npages));
    CHECK(!h.roots[0] && t.npages == 4 + 3 * DEPTH);
    check_ownership(ops, fd, 0);
    CHECK(!isam_tree_remove(ops, fd, tree.schema, 1, keys, 1) && errno == ENOENT);

    CHECK(isam_tree_insert(ops, fd, tree.schema, 1, keys + 1, 2));
    CHECK(isam_io_close(ops, fd));
    CHECK(isam_idx_open(ops, path, ISAM_IO_OPEN_READONLY, &fd, &h, &t.npages));
    t.fd = fd;
    t.root = h.roots[0];
    CHECK(t.root && t.npages == 4 + 3 * DEPTH);
    check_ownership(ops, fd, t.root);
    CHECK(isam_tree_lookup(&t, keys + 1, ISAM_SEEK_EQ, &id) && id == 2);
    CHECK(isam_io_close(ops, fd));
    CHECK(isam_io_unlink(ops, path));
}

/* A damaged sibling can become the final child without being
 * followed during descent. Reject it before retiring the good leaf. */
static void damaged_deletion(void)
{
    const unsigned char keys[] = {10, 20, 30, 40, 50, 60};
    const uint64_t ids[] = {1, 2, 3, 4, 5, 6};
    const unsigned char bad[] = {PAGES, 3, 7, 1, 2, 6};
    build(keys, ids, true);
    delete_entry(60, 6, 0, 6, 0);
    retiring = true;
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        pages[3][17] = bad[i];
        delete_entry(50, 5, EIO, 0, 0);
        CHECK(!writes);
    }

    retiring = false;

    /* Three leaves under one root. The middle leaf is locally
     * sorted but lowering its bound to 15 would cross 20. */
    build(keys, ids, true);
    struct isam_node root = {
        .level = 1, .count = 2, .final_child = 6,
        .entries = { { keys + 1, 0, 4 }, { keys + 3, 0, 5 } }
    };
    encode(7, &root);
    pages[5][16] = 15;
    delete_entry(40, 4, EIO, 0, 0);
    CHECK(!writes);
}

/* Retry each deletion from the same image. Failing callback n
 * must leave exactly the writes completed before callback n. */
enum { CHUNK = 2000 };
static unsigned char expected_image[PAGES][PAGE];
static int injected;

static status_t interrupt_io(int error)
{
    CHECK(stop && calls < stop);
    if (++calls == stop) {
        injected = error;
        return fail(error);
    }

    return success;
}

static status_t short_read(void *context, int fd, off_t offset, void *dest,
    size_t len, size_t *done)
{
    if (!interrupt_io(EACCES))
        return failure;

    return read_page(context, fd, offset, dest, len, done);
}

static status_t short_write(void *context, int fd, off_t offset,
    const void *src, size_t len, size_t *done)
{
    CHECK(!context && fd == 3 && offset >= 0 && offset < PAGES * PAGE);
    size_t page = (size_t)offset / PAGE;
    size_t pos = (size_t)offset % PAGE;
    CHECK(src && done && len && len <= PAGE - pos);
    size_t bytes = len < CHUNK ? len : CHUNK;
    if (!interrupt_io(ENOSPC)) {
        CHECK(!memcmp(pages, expected_image, sizeof pages));
        /* On the next run this transfer will have completed. */
        memcpy(expected_image[page] + pos, src, bytes);
        return failure;
    }

    memcpy(pages[page] + pos, src, bytes);
    *done = bytes;
    return success;
}

static status_t fault_size(void *context, int fd, off_t *size)
{
    if (!interrupt_io(EBADF))
        return failure;

    return file_size(context, fd, size);
}

static size_t removal_failures(unsigned char key, uint64_t id, uint64_t root)
{
    const struct isam_io_ops backend = {
        .read_at = short_read, .write_at = short_write, .get_size = fault_size
    };
    target = key;
    memcpy(before, pages, sizeof pages);
    memcpy(expected_image, pages, sizeof pages);
    limit = CHUNK;
    for (stop = 1; stop < 256; stop++) {
        memcpy(pages, before, sizeof pages);
        calls = reads = 0;
        injected = errno = 0;
        status_t rc = isam_tree_remove(&backend, 3, tree.schema, 1, &key, id);
        if (calls < stop) {
            CHECK(rc && !injected);
            break;
        }

        CHECK(!rc && injected && errno == injected);
        if (injected != ENOSPC)
            CHECK(!memcmp(pages, expected_image, sizeof pages));

    }

    CHECK(stop < 256 && !memcmp(pages, expected_image, sizeof pages));
    limit = PAGE;
    reads = 0;
    struct isam_idx_header h;
    CHECK(isam_idx_header_decode(pages[0], PAGE, &h) && h.roots[0] == root);
    if (pages[2][4])
        check_ownership(&io, 3, root);
    else
        check_tree(12, 0, 0);

    return stop - 1;
}

static size_t deletion_faults(bool unique)
{
    const unsigned char asc[] = {10, 20, 30, 40, 50, 60};
    const unsigned char ties[] = {10, 20, 20, 20, 20, 30};
    const unsigned char *keys = unique ? asc : ties;
    const uint64_t ids[] = {8, 2, 5, 9, 12, 4};
    /* Empty leaf 5, then remove the entire left chain. The right
     * branch now has one child, so leaf 6 becomes the root. */
    const size_t order[] = {3, 2, 1, 0, 4, 5};
    const uint64_t roots[] = {7, 7, 7, 6, 6, 0};
    struct isam_idx_header h = { .record_len = 1, .roots = {7} };
    CHECK(isam_idx_header_encode(pages[0], PAGE, &h));
    build(keys, ids, unique);
    if (unique)
        move_middle_leaf(keys, ids, unique); /* Repair the higher bound. */

    size_t total = 0;
    for (size_t i = 0; i < sizeof order / sizeof order[0]; i++) {
        size_t pos = order[i];
        total += removal_failures(keys[pos], ids[pos], roots[i]);
    }

    stop = 0;
    return total;
}

int main(void)
{
    size_t faults = 0;
    for (size_t i = 0; i < 3; i++) {
        struct isam_schema *s = isam_schema_new(1, 1);
        CHECK(s != NULL);
        CHECK(isam_schema_add_primary(s,
            i == 2 ? ISAM_INDEX_UNIQUE : ISAM_INDEX_DUPLICATES));
        CHECK(isam_schema_add_index_part(s, 1, 0, 1,
            ISAM_KEY_BYTES | (i == 1 ? ISAM_KEY_DESCENDING : 0)));
        tree.schema = s;
        deletions(i == 2, i == 1);
        validate(i == 2, i == 1);
        if (i != 1)
            faults += deletion_faults(i == 2);

        if (!i)
            boundaries();

        if (i == 2) {
            failures();
            insert_failures();
            reopen_insert();
            deep_removal();
            damaged_deletion();
        } else {
            model(i == 1);
            insert_model(i == 1);
            full_leaf();
        }

        isam_schema_free(s);
    }

    struct isam_schema *wide = isam_schema_new(241, 241);
    CHECK(wide != NULL && isam_schema_add_primary(wide, ISAM_INDEX_UNIQUE));
    CHECK(isam_schema_add_index_part(wide, 1, 0, 241, ISAM_KEY_BYTES));
    tree.schema = wide;
    unsigned char key[241] = {0};
    uint64_t id = 42;
    reads = writes = 0;
    CHECK(!isam_tree_lookup(&tree, key, ISAM_SEEK_EQ, &id) && errno == E2BIG);
    CHECK(id == 42);
    CHECK(!isam_tree_insert(&io, 3, wide, 1, key, 1) && errno == E2BIG);
    CHECK(!isam_tree_remove(&io, 3, wide, 1, key, 1) && errno == E2BIG);

    struct isam_split split;
    struct isam_node leaf = {0};
    unsigned char buf[PAGE];
    CHECK(!isam_insert_start(&split, &tree, key, 1, buf) && errno == E2BIG);
    CHECK(!isam_leaf_insert(&leaf, isam_schema_get_index(wide, 1), key, 1));
    CHECK(errno == E2BIG && !leaf.count && !reads && !writes);
    isam_schema_free(wide);

    printf("ISAM deletion, short transfers and %zu I/O failures: OK\n", faults);
    puts("ISAM tree validation, ownership and read failures: OK");
    puts("ISAM tree insert, page writes, model and reopen: OK");
    puts("ISAM tree deletion, surviving leaves and exact ancestor bounds: OK");
    puts("ISAM empty leaves, ancestor repair and 255 detached pages: OK");
    puts("ISAM root contraction, empty tree and page reuse after reopen: OK");
    puts("ISAM tree lookup, boundaries, predecessor and read failures: OK");
    return EXIT_SUCCESS;
}
#endif
