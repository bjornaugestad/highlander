#include "isam_node.h"
#include "isam_bitset.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef CHECK_ISAM

enum { PAGE = 4096, WIDTH = 240, MAX_PAGES = 514 };
static unsigned char pages[MAX_PAGES][PAGE];
static size_t used, reads, fail_at, missing, depth;
static bool unique;
static size_t fault_step;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d unique=%d depth=%zu missing=%zu read=%zu fault=%zu " \
            "errno=%d: %s\n", __func__, __LINE__, unique, depth, missing, \
            reads, fault_step, errno, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static status_t read_page(void *context, int fd, off_t offset, void *dest,
    size_t len, size_t *nread)
{
    CHECK(!context && fd == 3 && offset >= PAGE && offset % PAGE == 0);
    size_t id = (size_t)offset / PAGE;
    CHECK(id < used && len == PAGE);
    if (++reads == fail_at)
        return fail(EACCES);

    memcpy(dest, pages[id], PAGE);
    *nread = PAGE;
    return success;
}

/* No write callback. Only the test installs the returned images. */
static const struct isam_io_ops io = { .read_at = read_page };
static struct isam_tree tree = { .ops = &io, .fd = 3, .index_id = 1 };

static void key_for(size_t value, unsigned char *key)
{
    memset(key, 0, WIDTH);
    if (unique) {
        key[0] = (unsigned char)(value / 256);
        key[1] = (unsigned char)(value % 256);
    }
}

/* Build a complete ordered tree, omitting one rank. All leaves are
 * full. Each internal level has either one or the maximum separators.
 */
static size_t rank;
static size_t build(size_t level, size_t full_levels)
{
    size_t id = used++;
    CHECK(id < MAX_PAGES);
    struct isam_node node = { .level = (uint8_t)level };
    unsigned char keys[16][WIDTH];
    node.count = level ? (level < full_levels ? (unique ? 16 : 15) : 1) : 16;
    for (size_t i = 0; i < node.count; i++) {
        if (level)
            node.entries[i].child_id = build(level - 1, full_levels);
        else
            rank++;

        size_t value = rank >= missing ? rank + 1 : rank;
        key_for(value, keys[i]);
        node.entries[i].key = keys[i];
        node.entries[i].record_id = level && unique ? 0 : value;
    }

    if (level)
        node.final_child = build(level - 1, full_levels);

    CHECK(isam_node_encode(tree.schema, 1, &node, pages[id], PAGE));
    return id;
}

static bool seen[MAX_PAGES];

static void verify(size_t id, size_t level)
{
    CHECK(id && id < used && !seen[id]);
    seen[id] = true;
    struct isam_node node;
    CHECK(isam_node_decode(tree.schema, 1, pages[id], PAGE, &node));
    CHECK(node.level == level);
    CHECK(node.count || level); /* isam_tree_check also checks the root. */
    for (size_t i = 0; i < node.count; i++) {
        const struct isam_node_entry *e = &node.entries[i];
        if (level)
            verify(e->child_id, level - 1);
        else
            rank++;

        unsigned char expected[WIDTH];
        key_for(rank, expected);
        CHECK(!memcmp(e->key, expected, WIDTH));
        CHECK(e->record_id == (level && unique ? 0 : rank));
    }

    if (level)
        verify(node.final_child, level - 1);
}

static void reset(size_t height, size_t full_levels, size_t value)
{
    depth = height;
    missing = value;
    reads = fail_at = rank = 0;
    used = 3;
    tree.root = build(height - 1, full_levels);
    tree.npages = used;
}

static void check_pages(uint64_t nslots)
{
    struct isam_bitset *set = isam_bitset_new(used - 1);
    CHECK(set != NULL);
    CHECK(isam_tree_check(&tree, nslots, set));
    for (size_t i = 3; i < used; i++)
        CHECK(isam_bitset_has(set, i));

    isam_bitset_free(set);
}

static void cascade(size_t height, size_t full_levels, size_t value)
{
    reset(height, full_levels, value);
    size_t total = rank + 1;
    CHECK(value <= total);
    unsigned char key[WIDTH], left[PAGE], right[PAGE];
    key_for(value, key);
    struct isam_split s;
    CHECK(isam_insert_start(&s, &tree, key, value, left));
    CHECK(s.height == height && s.splits == full_levels && !s.level);
    CHECK(reads == height);
    memset(key, 0xaa, sizeof key);

    size_t steps = full_levels < height ? full_levels + 1 : height;
    for (size_t i = 0; i < steps; i++) {
        CHECK(s.level == i && used < MAX_PAGES);
        size_t id = s.path[i].page;
        CHECK(id && id < tree.npages);
        size_t sibling = i < full_levels ? used++ : 0;
        uint64_t previous = s.new_child;
        CHECK(isam_split_next(&s, sibling, left, sibling ? right : NULL));
        if (sibling && value == total) {
            /* Every left page keeps its old maximum on append. */
            CHECK(!memcmp(left, pages[id], PAGE));
            unsigned char expected[WIDTH];
            key_for(total - 1, expected);
            CHECK(!memcmp(s.key, expected, WIDTH));
            CHECK(s.record_id == (unique ? 0 : total - 1));
            struct isam_node node;
            CHECK(isam_node_decode(tree.schema, 1, right, PAGE, &node));
            CHECK(node.level == i);
            if (i)
                CHECK(!node.count && node.final_child == previous);
            else
                CHECK(node.count == 1 && node.entries[0].record_id == value);

        } else if (sibling && i) {
            /* A promotion at the end can still be a median split. */
            struct isam_node node;
            CHECK(isam_node_decode(tree.schema, 1, right, PAGE, &node));
            CHECK(node.count == 8);
        }

        memcpy(pages[id], left, PAGE);
        if (sibling)
            memcpy(pages[sibling], right, PAGE);
    }

    CHECK(s.level == steps && reads == height + steps);
    if (full_levels == height) {
        /* Model the caller consuming the pending promotion. */
        struct isam_node root = {
            .level = (uint8_t)height, .count = 1, .final_child = s.new_child,
            .entries = { { s.key, s.record_id, tree.root } }
        };
        CHECK(used < MAX_PAGES);
        tree.root = used++;
        CHECK(isam_node_encode(tree.schema, 1, &root, pages[tree.root], PAGE));
        height++;
    }

    tree.npages = used;
    memset(seen, 0, sizeof seen);
    rank = 0;
    verify(tree.root, height - 1);
    CHECK(rank == total);
    check_pages(total);
    for (size_t i = 3; i < used; i++)
        CHECK(seen[i]);

    uint64_t found;
    key_for(value, key);
    CHECK(isam_tree_lookup(&tree, key, ISAM_SEEK_EQ, &found));
    CHECK(found == (unique ? value : 1));
    CHECK(isam_tree_lookup(&tree, key, ISAM_SEEK_LE, &found));
    CHECK(found == (unique ? value : total));
}

static void failures(void)
{
    reset(3, 3, 3);
    unsigned char key[WIDTH], left[PAGE], right[PAGE];
    struct isam_split s;
    key_for(2, key);
    CHECK(!isam_insert_start(&s, &tree, key, 2, left) && errno == EEXIST);
    key_for(3, key);
    for (size_t i = 1; i <= 6; i++) {
        reads = 0;
        fail_at = i;
        status_t rc = isam_insert_start(&s, &tree, key, 3, left);
        if (i <= 3) {
            CHECK(!rc && errno == EACCES);
            continue;
        }

        CHECK(rc);
        for (size_t j = 0; j < i - 3; j++) {
            rc = isam_split_next(&s, used + j, left, right);
            if (j == i - 4)
                CHECK(!rc && errno == EACCES && s.level == j);
            else
                CHECK(rc);
        }
    }

    fail_at = 0;
    CHECK(isam_insert_start(&s, &tree, key, 3, left));
    CHECK(isam_split_next(&s, used, left, right));
    /* A valid-looking parent now points at another leaf. */
    pages[s.path[1].page][16 + WIDTH + (unique ? 0 : 8)]++;
    CHECK(!isam_split_next(&s, used + 1, left, right));
    CHECK(errno == EIO && s.level == 1);

    /* The append path must still end in the original final child. */
    reset(3, 3, SIZE_MAX);
    size_t value = rank + 1;
    key_for(value, key);
    CHECK(isam_insert_start(&s, &tree, key, value, left));
    CHECK(isam_split_next(&s, used, left, right));
    pages[s.path[1].page][8] ^= 1;
    CHECK(!isam_split_next(&s, used + 1, left, right));
    CHECK(errno == EIO && s.level == 1);

    /* A loose separator routes 17 after 16 in a bounded leaf.
     * Reject the inconsistent path before allocation or writes. */
    reset(3, 3, 17);
    key_for(17, key);
    pages[4][16 + (unique ? 1 : WIDTH)] = 17;
    CHECK(!isam_insert_start(&s, &tree, key, 17, left) && errno == EIO);

    /* The parent has room, but its damaged upper bound equals
     * the promoted median. Both pages are locally ordered. */
    reset(2, 1, 3);
    key_for(3, key);
    pages[tree.root][16 + (unique ? 1 : WIDTH)] = 9;
    CHECK(isam_insert_start(&s, &tree, key, 3, left));
    CHECK(s.splits == 1 && isam_split_next(&s, used, left, right));
    CHECK(!isam_split_next(&s, 0, left, NULL) && errno == EIO);
    CHECK(s.level == 1);
}

static void limits(void)
{
    struct isam_split s;
    unsigned char key[WIDTH], left[PAGE];
    key_for(17, key);
    tree.root = 0;
    CHECK(!isam_insert_start(&s, &tree, key, 17, left) && errno == ENOTSUP);

    reset(1, 1, 17);
    struct isam_node node;
    unsigned char source[PAGE];
    memcpy(source, pages[3], PAGE);
    CHECK(isam_node_decode(tree.schema, 1, source, PAGE, &node));
    node.count--;
    CHECK(isam_node_encode(tree.schema, 1, &node, pages[3], PAGE));
    CHECK(isam_insert_start(&s, &tree, key, 17, left) && !s.splits);
    node.count++;
    CHECK(isam_node_encode(tree.schema, 1, &node, pages[3], PAGE));

    /* Model only the selected path. No off-path child is read. */
    node.count = unique ? 16 : 15;
    for (size_t i = 0; i < node.count; i++) {
        node.entries[i].child_id = 300 + i;
        if (unique)
            node.entries[i].record_id = 0;
    }

    for (size_t level = 1; level <= UINT8_MAX; level++) {
        node.level = (uint8_t)level;
        node.final_child = level + 2;
        CHECK(isam_node_encode(tree.schema, 1, &node, pages[level + 3], PAGE));
    }

    used = MAX_PAGES;
    tree.npages = used;
    tree.root = UINT8_MAX + 3;
    reads = 0;
    CHECK(!isam_insert_start(&s, &tree, key, 17, left) && errno == EOVERFLOW);
    CHECK(reads == 256);
    node.count--;
    CHECK(isam_node_encode(tree.schema, 1, &node, pages[tree.root], PAGE));
    CHECK(isam_insert_start(&s, &tree, key, 17, left));
    CHECK(s.height == 256 && s.splits == 255);
}

/* Two sparse subtrees below a level-255 root. */
static void deepest_tree(void)
{
    unsigned char keys[2][WIDTH];
    struct isam_node node = {0};
    used = 3;
    reads = fail_at = 0;
    for (size_t i = 0; i < 2; i++) {
        key_for(i + 1, keys[i]);
        node = (struct isam_node){
            .count = 1, .entries = { { keys[i], i + 1, 0 } }
        };
        CHECK(isam_node_encode(tree.schema, 1, &node, pages[used], PAGE));
        used++;
        for (size_t level = 1; level < UINT8_MAX; level++) {
            node.count = 0;
            node.level = (uint8_t)level;
            node.final_child = used - 1;
            CHECK(isam_node_encode(tree.schema, 1, &node, pages[used], PAGE));
            used++;
        }
    }

    node.level = UINT8_MAX;
    node.final_child = used - 1;
    node.count = 1;
    node.entries[0] = (struct isam_node_entry){ keys[0], unique ? 0 : 1, UINT8_MAX + 2 };
    tree.root = used++;
    tree.npages = used;
    CHECK(isam_node_encode(tree.schema, 1, &node, pages[tree.root], PAGE));
    check_pages(2);
}

struct cascade_fault {
    size_t calls;
    size_t stop;
    size_t writes;
    size_t bytes[MAX_PAGES];
    bool append;
    bool full_root;
    int error;
};

static status_t inject(struct cascade_fault *p, int error)
{
    CHECK(p && p->calls < p->stop);
    if (++p->calls == p->stop) {
        p->error = error;
        return fail(error);
    }

    return success;
}

static status_t short_read(void *context, int fd, off_t offset,
    void *dest, size_t len, size_t *done)
{
    CHECK(fd >= 0 && offset >= 0 && dest && len && done);
    if (!inject(context, EACCES))
        return failure;

    return isam_io_read_at(isam_io_posix_ops(), fd, offset, dest,
        len > 2000 ? 2000 : len, done);
}

static status_t short_write(void *context, int fd, off_t offset,
    const void *src, size_t len, size_t *done)
{
    CHECK(fd >= 0 && offset >= 0 && src && len && done);
    struct cascade_fault *p = context;
    size_t page = (size_t)offset / PAGE;
    CHECK(p && page < MAX_PAGES && len <= PAGE - (size_t)offset % PAGE);
    if (page >= 3 && page < used && p->append)
        CHECK(page == tree.root && !p->full_root);

    if (!inject(p, ENOSPC))
        return failure;

    if (!isam_io_write_at(isam_io_posix_ops(), fd, offset, src,
        len > 2000 ? 2000 : len, done))
        return failure;

    p->writes++;
    p->bytes[page] += *done;
    return success;
}

static status_t file_size(void *context, int fd, off_t *size)
{
    CHECK(fd >= 0 && size);
    if (!inject(context, EBADF))
        return failure;

    return isam_io_get_size(isam_io_posix_ops(), fd, size);
}

/* Start from the same three-level tree for every failed callback.
 * The root either absorbs a promotion or splits into a fourth level.
 */
static size_t cascade_failures(size_t levels, bool append)
{
    CHECK(levels == 2 || levels == 3);
    reset(3, levels, append ? SIZE_MAX : (levels == 2 ? 151 : 1913));
    size_t total = rank + 1;
    if (append)
        missing = total;

    unsigned char key[WIDTH];
    key_for(missing, key);
    struct isam_idx_header h = { .record_len = WIDTH, .roots = {tree.root} };
    CHECK(isam_idx_header_encode(pages[0], PAGE, &h));
    memset(pages[1], 0, PAGE);
    memset(pages[2], 0, PAGE);
    pages[1][0] = 3;
    pages[2][0] = 1;
    FILE *fp = tmpfile();
    CHECK(fp);
    int fd = fileno(fp);
    const struct isam_io_ops *ops = isam_io_posix_ops();
    CHECK(isam_io_write_exact(ops, fd, 0, pages, used * PAGE));

    /* Recycle two listed pages before appending. */
    for (size_t i = 0; i < 2; i++) {
        uint64_t page;
        CHECK(isam_idx_page_alloc(ops, fd, &page) && page == used + i);
    }

    CHECK(isam_idx_page_release(ops, fd, used));
    CHECK(isam_idx_page_release(ops, fd, used + 1));

    off_t size;
    CHECK(used + 2 <= MAX_PAGES);
    CHECK(isam_io_get_size(ops, fd, &size) && size == (off_t)(used + 2) * PAGE);
    CHECK(isam_io_read_exact(ops, fd, 0, pages, (size_t)size));
    unsigned char *after = malloc((size_t)size);
    CHECK(after);
    struct cascade_fault fault;
    const struct isam_io_ops backend = {
        .context = &fault, .read_at = short_read, .write_at = short_write,
        .get_size = file_size
    };
    size_t step;
    for (step = 1; step < 256; step++) {
        fault_step = step;
        fault = (struct cascade_fault){
            .stop = step, .append = append, .full_root = levels == 3
        };
        CHECK(ftruncate(fd, size) == 0);
        CHECK(isam_io_write_exact(ops, fd, 0, pages, (size_t)size));
        status_t result = isam_tree_insert(&backend, fd, tree.schema, 1, key, missing);
        if (fault.calls < step) {
            CHECK(result && fault.writes);
            break;
        }

        CHECK(!result && fault.error && errno == fault.error);
        if (!fault.writes) {
            off_t bytes;
            CHECK(isam_io_get_size(ops, fd, &bytes) && bytes == size);
            CHECK(isam_io_read_exact(ops, fd, 0, after, (size_t)size));
            CHECK(!memcmp(after, pages, (size_t)size));
        }
    }

    CHECK(step < 256);
    CHECK(isam_io_read_exact(ops, fd, 0, after, (size_t)size));
    for (size_t i = 3; i < used; i++) {
        bool changed = memcmp(pages[i], after + i * PAGE, PAGE) != 0;
        CHECK(fault.bytes[i] == (changed ? PAGE : 0));
    }

    free(after);
    CHECK(isam_idx_read_metadata(ops, fd, &h, &tree.npages));
    CHECK(tree.npages == used + (levels == 3 ? 4 : 2));
    CHECK((tree.root != h.roots[0]) == (levels == 3));
    tree.root = h.roots[0];
    used = tree.npages;
    CHECK(used <= MAX_PAGES);
    CHECK(isam_io_read_exact(ops, fd, 0, pages, used * PAGE));
    CHECK(fclose(fp) == 0);
    memset(seen, 0, sizeof seen);
    rank = 0;
    verify(tree.root, levels);
    CHECK(rank == total);
    check_pages(total);
    fault_step = 0;
    return step - 1;
}

struct write_fault {
    size_t calls;
    size_t stop;
};

static status_t fail_growth(void *context, int fd, off_t offset,
    const void *src, size_t len, size_t *nwritten)
{
    struct write_fault *p = context;
    /* Reserve sibling and root, write both halves, root, dictionary. */
    static const off_t order[] = {4, 5, 4, 3, 5, 0};
    CHECK(p && p->calls < p->stop && p->stop <= sizeof order / sizeof *order);
    CHECK(offset == order[p->calls] * PAGE && len == PAGE);
    if (++p->calls == p->stop)
        return fail(ENOSPC);

    return isam_io_write_at(isam_io_posix_ops(), fd, offset, src, len, nwritten);
}

/* Each failed mutation gets a disposable copy of the full leaf root. */
static void growth_failures(int fd)
{
    const struct isam_io_ops *ops = isam_io_posix_ops();
    unsigned char before[4 * PAGE], after[4 * PAGE], key[WIDTH];
    CHECK(isam_io_read_exact(ops, fd, 0, before, sizeof before));
    key_for(9, key);
    for (size_t i = 1; i <= 6; i++) {
        FILE *fp = tmpfile();
        CHECK(fp);
        int copy = fileno(fp);
        CHECK(isam_io_write_exact(ops, copy, 0, before, sizeof before));
        struct write_fault fault = { .stop = i };
        struct isam_io_ops io_fault = *ops;
        io_fault.context = &fault;
        io_fault.write_at = fail_growth;
        CHECK(!isam_tree_insert(&io_fault, copy, tree.schema, 1, key, 9));
        CHECK(errno == ENOSPC && fault.calls == i);
        CHECK(isam_io_read_exact(ops, copy, 0, after, sizeof after));
        CHECK(!memcmp(before, after, i <= 4 ? sizeof before : PAGE));
        CHECK(fclose(fp) == 0);
    }
}

/* Grow from an empty dictionary. Alternate descriptors so each
 * must observe root changes made through the other one. */
static void grow(void)
{
    const struct isam_io_ops *ops = isam_io_posix_ops();
    char dir[] = "./isam-grow-XXXXXX";
    char path[sizeof dir + sizeof "/test.idx"];
    CHECK(mkdtemp(dir));
    CHECK(snprintf(path, sizeof path, "%s/test.idx", dir) > 0);
    CHECK(isam_idx_create(ops, path, WIDTH));
    int fd[2];
    CHECK(isam_io_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd[0]));
    CHECK(isam_io_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd[1]));
    uint64_t id;
    CHECK(isam_idx_page_alloc(ops, fd[0], &id) && id == 3);
    CHECK(isam_idx_page_release(ops, fd[0], id));

    /* After inserting the median, sequential splits keep 16 entries
     * per full leaf. Force root growth even for unique separators. */
    enum { total = 266 };
    unsigned char key[WIDTH];
    uint64_t root = 0, npages = 0;
    struct isam_idx_header h;
    depth = 0;
    for (size_t i = 1; i <= total; i++) {
        size_t value = i == 17 ? 9 : (i >= 9 && i < 17 ? i + 1 : i);
        key_for(value, key);
        CHECK(isam_tree_insert(ops, fd[i % 2], tree.schema, 1, key, value));
        CHECK(isam_idx_read_metadata(ops, fd[0], &h, &npages));
        if (i == 1)
            CHECK(h.roots[0] == 3 && npages == 4);

        if (i == 16)
            growth_failures(fd[0]);

        if (i == 17)
            CHECK(h.roots[0] == 5 && npages == 6);

        if (i == 26 || i == 41)
            CHECK(h.roots[0] == 5 && npages == 7);

        if (i == 42)
            CHECK(h.roots[0] == 5 && npages == 8);

        if (root && h.roots[0] != root)
            depth++;

        root = h.roots[0];
        if (i == 16 || i == 17 || i == total) {
            CHECK(!isam_tree_insert(ops, fd[0], tree.schema, 1, key,
                unique ? 999 : value) && errno == EEXIST);
            uint64_t after;
            CHECK(isam_idx_read_metadata(ops, fd[1], &h, &after));
            CHECK(h.roots[0] == root && after == npages);
        }
    }

    CHECK(depth == 2 && npages < MAX_PAGES);
    CHECK(isam_io_close(ops, fd[0]) && isam_io_close(ops, fd[1]));
    struct isam_tree disk = { .ops = ops, .schema = tree.schema, .index_id = 1 };
    CHECK(isam_idx_open(ops, path, ISAM_IO_OPEN_READONLY,
        &disk.fd, &h, &disk.npages));
    disk.root = h.roots[0];
    CHECK(disk.root == root && disk.npages == npages);
    struct isam_bitset *set = isam_bitset_new(npages - 1);
    CHECK(set && isam_tree_check(&disk, total, set));
    used = npages;
    for (size_t i = 3; i < used; i++) {
        CHECK(isam_bitset_has(set, i));
        CHECK(isam_io_read_exact(ops, disk.fd, (off_t)i * PAGE, pages[i], PAGE));
    }

    isam_bitset_free(set);
    memset(seen, 0, sizeof seen);
    rank = 0;
    verify(root, depth);
    CHECK(rank == total);
    for (size_t i = 1; i <= rank; i++) {
        key_for(i, key);
        CHECK(isam_tree_lookup(&disk, key, ISAM_SEEK_EQ, &id));
        CHECK(id == (unique ? i : 1));
    }

    CHECK(isam_io_close(ops, disk.fd));
    CHECK(isam_io_unlink(ops, path) && !rmdir(dir));
}

int main(void)
{
    size_t injected = 0;
    for (size_t i = 0; i < 2; i++) {
        unique = i == 0;
        struct isam_schema *schema = isam_schema_new(WIDTH, WIDTH);
        CHECK(schema != NULL);
        CHECK(isam_schema_add_primary(schema,
            unique ? ISAM_INDEX_UNIQUE : ISAM_INDEX_DUPLICATES));
        CHECK(isam_schema_add_index_part(schema, 1, 0, WIDTH, ISAM_KEY_BYTES));
        tree.schema = schema;
        cascade(1, 1, 9);
        for (size_t levels = 1; levels <= 3; levels++) {
            size_t fanout = unique ? 17 : 16;
            size_t total = 16 * (levels >= 2 ? fanout : 2) *
                (levels == 3 ? fanout : 2);
            cascade(3, levels, 1);
            cascade(3, levels, total / 2 + 1);
            cascade(3, levels, total);
            cascade(3, levels, total + 1);
        }

        /* Incoming entry and both resulting separators are medians. */
        if (!unique)
            cascade(3, 3, 1913);

        failures();
        limits();
        deepest_tree();
        grow();
        for (size_t levels = 2; levels <= 3; levels++) {
            injected += cascade_failures(levels, false);
            injected += cascade_failures(levels, true);
        }
        isam_schema_free(schema);
    }

    printf("ISAM cascading splits, short transfers and %zu I/O failures: OK\n",
        injected);
    puts("ISAM persistent insertion, root growth and reopen: OK");
    puts("ISAM tree validation after splits and at 256 levels: OK");
    puts("ISAM split propagation, child ownership and read failures: OK");
    return EXIT_SUCCESS;
}
#endif
