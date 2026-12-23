#include "isam_node.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef CHECK_ISAM

static uint32_t seed;
static size_t step;
static size_t slot;
static const char *operation = "setup";

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d seed=%" PRIu32 " step=%zu %s slot=%zu " \
            "errno=%d: %s\n", __func__, __LINE__, seed, step, operation, \
            slot, errno, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static struct isam_schema *fixture(uint32_t flags, size_t width)
{
    struct isam_schema *s = isam_schema_new(width, width);
    CHECK(s != NULL);
    CHECK(isam_schema_add_primary(s, flags));
    CHECK(isam_schema_add_index_part(s, 1, 0, width, ISAM_KEY_BYTES));
    return s;
}

static void duplicates(void)
{
    struct isam_schema *s = fixture(ISAM_INDEX_DUPLICATES, 1);
    const struct isam_index_def *d = isam_schema_get_index(s, 1);
    struct isam_node leaf = {0};
    const unsigned char keys[] = {20, 30, 20, 10, 20, 20};
    const uint64_t ids[] = {12, 4, 5, 8, 2, 9};
    const uint64_t expected[] = {8, 2, 5, 9, 12, 4};
    for (size_t i = 0; i < 6; i++)
        CHECK(isam_leaf_insert(&leaf, d, keys + i, ids[i]));

    CHECK(isam_node_check_order(&leaf, d));
    CHECK(leaf.count == 6);
    for (size_t i = 0; i < 6; i++)
        CHECK(leaf.entries[i].record_id == expected[i]);

    unsigned char page[4096], rewritten[4096];
    CHECK(isam_node_encode(s, 1, &leaf, page, sizeof page));
    CHECK(isam_node_decode(s, 1, page, sizeof page, &leaf));
    CHECK(isam_node_check_order(&leaf, d));
    CHECK(!isam_leaf_insert(&leaf, d, keys, 5) && errno == EEXIST);
    CHECK(!isam_leaf_remove(&leaf, d, keys, 4) && errno == ENOENT);
    CHECK(isam_leaf_remove(&leaf, d, keys, 5));
    CHECK(isam_leaf_remove(&leaf, d, keys, 2));
    CHECK(leaf.entries[1].record_id == 9);
    CHECK(isam_leaf_insert(&leaf, d, keys, 2));
    CHECK(leaf.count == 5 && leaf.entries[1].record_id == 2);
    CHECK(leaf.entries[2].record_id == 9 && leaf.entries[3].record_id == 12);
    CHECK(isam_node_encode(s, 1, &leaf, rewritten, sizeof rewritten));
    for (size_t i = 16 + 5 * 9; i < sizeof rewritten; i++)
        CHECK(rewritten[i] == 0);

    /* Keep the page structurally valid while corrupting the order. */
    for (size_t i = 0; i < 3; i++) {
        memcpy(rewritten, page, sizeof page);
        if (i == 0)
            rewritten[16] = 40;
        else
            rewritten[16 + 2 * 9 + 1] = i == 1 ? 2 : 1;

        CHECK(isam_node_decode(s, 1, rewritten, sizeof rewritten, &leaf));
        CHECK(!isam_node_check_order(&leaf, d) && errno == EIO);
    }

    isam_schema_free(s);
}

static void capacity(void)
{
    struct isam_schema *s = fixture(ISAM_INDEX_UNIQUE, 1);
    const struct isam_index_def *d = isam_schema_get_index(s, 1);
    struct isam_node leaf = {0};
    const unsigned char key[240] = {0};
    CHECK(!isam_leaf_remove(&leaf, d, key, 1) && errno == ENOENT);
    CHECK(isam_leaf_insert(&leaf, d, key, 1));
    CHECK(!isam_leaf_remove(&leaf, d, key, 2) && errno == ENOENT);
    CHECK(!isam_leaf_insert(&leaf, d, key, 2) && errno == EEXIST);
    CHECK(isam_leaf_remove(&leaf, d, key, 1));
    CHECK(!leaf.count && leaf.entries[0].key == NULL);
    isam_schema_free(s);

    s = fixture(ISAM_INDEX_DUPLICATES, 1);
    d = isam_schema_get_index(s, 1);
    for (size_t i = 453; i > 0; i--)
        CHECK(isam_leaf_insert(&leaf, d, key, i));

    unsigned char before[sizeof leaf];
    memcpy(before, &leaf, sizeof leaf);
    CHECK(!isam_leaf_insert(&leaf, d, key, 453) && errno == EEXIST);
    CHECK(!isam_leaf_insert(&leaf, d, key, 454) && errno == ENOSPC);
    CHECK(memcmp(before, &leaf, sizeof leaf) == 0);
    CHECK(isam_leaf_remove(&leaf, d, key, 453));
    CHECK(isam_leaf_insert(&leaf, d, key, UINT64_MAX));
    CHECK(leaf.entries[452].record_id == UINT64_MAX);
    CHECK(isam_node_check_order(&leaf, d));
    isam_schema_free(s);

    s = fixture(ISAM_INDEX_DUPLICATES, 240);
    d = isam_schema_get_index(s, 1);
    leaf = (struct isam_node){0};
    for (size_t i = 1; i <= 16; i++)
        CHECK(isam_leaf_insert(&leaf, d, key, i));

    CHECK(!isam_leaf_insert(&leaf, d, key, 17) && errno == ENOSPC);
    CHECK(leaf.count == 16);
    isam_schema_free(s);

    s = fixture(ISAM_INDEX_UNIQUE, 240);
    d = isam_schema_get_index(s, 1);
    CHECK(!isam_node_check_order(&leaf, d) && errno == EIO);
    isam_schema_free(s);
}

/* Independent model. Sort live records by group ASC, score DESC, ID ASC.
 * Only the input to the library uses the serialized score. */
struct row {
    int group;
    int score;
    size_t id;
};

static int compare(const void *a, const void *b)
{
    const struct row *x = a;
    const struct row *y = b;
    if (x->group != y->group)
        return x->group - y->group;

    if (x->score != y->score)
        return y->score - x->score;

    return (x->id > y->id) - (x->id < y->id);
}

static void model(uint32_t flags, uint32_t initial)
{
    enum { SLOTS = 64 };
    struct isam_schema *s = isam_schema_new(3, 3);
    CHECK(s != NULL && isam_schema_add_primary(s, flags));
    CHECK(isam_schema_add_index_part(s, 1, 0, 1, ISAM_KEY_BYTES));
    CHECK(isam_schema_add_index_part(s, 1, 1, 2,
        ISAM_KEY_UINT | ISAM_KEY_DESCENDING | ISAM_KEY_LITTLE_ENDIAN));
    const struct isam_index_def *d = isam_schema_get_index(s, 1);
    struct isam_node leaf = {0};
    unsigned char keys[SLOTS][3];
    struct row rows[SLOTS] = {0}, sorted[SLOTS];
    seed = initial;
    uint32_t state = seed;
    for (step = 0; step < 2048; step++) {
        state = state * UINT32_C(1664525) + UINT32_C(1013904223);
        slot = state >> 26;
        unsigned char *key = keys[slot];
        struct row *r = &rows[slot];
        if (r->id) {
            operation = "delete";
            CHECK(isam_leaf_remove(&leaf, d, key, r->id));
            r->id = 0;
        } else {
            operation = "insert";
            r->group = (int)((state >> 16) & 3);
            r->score = (int)((state >> 12) & 7) * 255;
            key[0] = (unsigned char)r->group;
            key[1] = (unsigned char)(r->score % 256);
            key[2] = (unsigned char)(r->score / 256);
            bool collision = false;
            for (size_t i = 0; i < SLOTS; i++) {
                if (rows[i].id && rows[i].group == r->group &&
                    rows[i].score == r->score)
                    collision = true;
            }

            status_t result = isam_leaf_insert(&leaf, d, key, slot + 1);
            if (flags == ISAM_INDEX_UNIQUE && collision) {
                CHECK(!result && errno == EEXIST);
            } else {
                CHECK(result);
                r->id = slot + 1;
            }
        }

        size_t n = 0;
        for (size_t i = 0; i < SLOTS; i++) {
            if (rows[i].id)
                sorted[n++] = rows[i];
        }

        qsort(sorted, n, sizeof sorted[0], compare);
        CHECK(isam_node_check_order(&leaf, d));
        CHECK(leaf.count == n);
        for (size_t i = 0; i < n; i++) {
            const struct isam_node_entry *e = &leaf.entries[i];
            CHECK(e->record_id == sorted[i].id && !e->child_id);
            CHECK(memcmp(e->key, keys[sorted[i].id - 1], 3) == 0);
        }
    }

    isam_schema_free(s);
}

/* C-ISAM 7.2 Figure 2-10. The median remains in the left leaf. */
static void manual_split(void)
{
    struct isam_schema *s = isam_schema_new(2, 2);
    CHECK(s != NULL && isam_schema_add_primary(s, ISAM_INDEX_UNIQUE));
    CHECK(isam_schema_add_index_part(s, 1, 0, 2,
        ISAM_KEY_UINT | ISAM_KEY_LITTLE_ENDIAN));
    const struct isam_index_def *d = isam_schema_get_index(s, 1);
    const unsigned char keys[][2] = {
        {18, 0}, {143, 0}, {158, 1}, {89, 0}, {44, 0}
    };
    struct isam_node left = {0}, right;
    for (size_t i = 0; i < 4; i++)
        CHECK(isam_leaf_insert(&left, d, keys[i], i + 1));

    CHECK(isam_leaf_split(&left, d, keys[4], 5, &right));
    CHECK(left.count == 3 && right.count == 2);
    CHECK(left.entries[0].record_id == 1 && left.entries[1].record_id == 5);
    CHECK(left.entries[2].record_id == 4 && left.entries[2].key == keys[3]);
    CHECK(right.entries[0].record_id == 2 && right.entries[1].record_id == 3);
    CHECK(isam_node_check_order(&left, d) && isam_node_check_order(&right, d));

    /* Figures 2-12 and 2-13. Start with [143, 414] and add 415..426. */
    operation = "Figures 2-12 and 2-13";
    unsigned char more[12][2];
    struct isam_node next = {0};
    for (size_t i = 0; i < 12; i++) {
        step = 415 + i;
        more[i][0] = (unsigned char)(step % 256);
        more[i][1] = (unsigned char)(step / 256);
        if (right.count < 4) {
            CHECK(isam_leaf_insert(&right, d, more[i], 6 + i));
            continue;
        }

        CHECK(step == 417 || step == 421 || step == 425);
        const unsigned char *maximum = more[i - 1];
        CHECK(isam_leaf_split(&right, d, more[i], 6 + i, &next));
        CHECK(right.count == 4 && right.entries[3].key == maximum);
        CHECK(next.count == 1 && next.entries[0].key == more[i]);
        CHECK(next.entries[0].record_id == 6 + i);
        right = next;
    }

    CHECK(right.count == 2 && right.entries[0].key == more[10]);
    CHECK(right.entries[1].key == more[11]);
    isam_schema_free(s);
}

static void reject_split(const struct isam_index_def *d,
    struct isam_node *left, uint64_t id)
{
    struct isam_node right;
    memset(&right, 0xa5, sizeof right);
    unsigned char a[sizeof *left], b[sizeof right];
    memcpy(a, left, sizeof a);
    memcpy(b, &right, sizeof b);
    CHECK(!isam_leaf_split(left, d, left->entries[0].key, id, &right));
    CHECK(errno == EEXIST);
    CHECK(!memcmp(a, left, sizeof a) && !memcmp(b, &right, sizeof b));
}

static void check_half(const struct isam_schema *s, const struct isam_node *p,
    const unsigned char *keys, size_t width, size_t first, size_t count)
{
    CHECK(p->count == count && !p->level && !p->final_child);
    for (size_t i = 0; i < count; i++) {
        const struct isam_node_entry *e = &p->entries[i];
        CHECK(e->key == keys + (first + i) * width);
        CHECK(e->record_id == first + i + 1 && !e->child_id);
    }

    /* Check encoding at the ends and on both sides of the median. */
    size_t n = 4080 / (width + 8);
    if (slot && slot != n && slot != n / 2 && slot != n / 2 + 1)
        return;

    unsigned char page[4096];
    memset(page, 0xa5, sizeof page);
    CHECK(isam_node_encode(s, 1, p, page, sizeof page));
    for (size_t i = 0; i < count; i++)
        CHECK(!memcmp(page + 16 + i * (width + 8), p->entries[i].key, width));

    for (size_t i = 16 + count * (width + 8); i < sizeof page; i++)
        CHECK(page[i] == 0);
}

/* Start with the expected order and omit one entry at a time.
 * Duplicate runs use identical bytes and ascending physical IDs.
 * Unique keys use decreasing two-byte prefixes in a DESC index. */
static void splits(size_t width, bool unique)
{
    operation = unique ? "unique split" : "duplicate split";
    step = width;
    struct isam_schema *s = isam_schema_new(width, width);
    CHECK(s != NULL && isam_schema_add_primary(s,
        unique ? ISAM_INDEX_UNIQUE : ISAM_INDEX_DUPLICATES));
    CHECK(isam_schema_add_index_part(s, 1, 0, width,
        unique ? ISAM_KEY_BYTES | ISAM_KEY_DESCENDING : ISAM_KEY_BYTES));
    const struct isam_index_def *d = isam_schema_get_index(s, 1);
    size_t n = 4080 / (width + 8);
    unsigned char keys[4080 + 240];
    memset(keys, 0x55, sizeof keys);
    if (unique) {
        for (size_t i = 0; i <= n; i++) {
            keys[i * width] = (unsigned char)((n - i) / 256);
            keys[i * width + 1] = (unsigned char)((n - i) % 256);
        }
    }

    struct isam_node left = {0}, right;
    for (slot = 0; slot <= n; slot++) {
        left.count = n;
        for (size_t i = 0; i < n; i++) {
            size_t j = i < slot ? i : i + 1;
            left.entries[i] = (struct isam_node_entry){
                keys + j * width, j + 1, 0
            };
        }

        if (!slot)
            reject_split(d, &left, unique ? UINT64_MAX : 2);

        unsigned char before[sizeof left];
        if (slot == n)
            memcpy(before, &left, sizeof before);

        CHECK(isam_leaf_split(&left, d, keys + slot * width, slot + 1, &right));
        if (slot == n)
            CHECK(!memcmp(before, &left, sizeof before));

        size_t split = slot == n ? n : (n + 2) / 2;
        check_half(s, &left, keys, width, 0, split);
        check_half(s, &right, keys, width, split, n + 1 - split);
        for (size_t i = split; i < n; i++)
            CHECK(!left.entries[i].key && !left.entries[i].record_id);
    }

    isam_schema_free(s);
}

int main(void)
{
    duplicates();
    capacity();
    model(ISAM_INDEX_UNIQUE, 45);
    model(ISAM_INDEX_DUPLICATES, 46);
    puts("ISAM single leaf order, removal, reuse and model: OK");
    operation = "Figure 2-10";
    seed = 0;
    step = slot = 0;
    manual_split();
    for (size_t k = 1; k <= 240; k++) {
        splits(k, false);
        if (k > 1)
            splits(k, true);
    }

    puts("ISAM median and sequential leaf splits, all positions and collisions: OK");
    return EXIT_SUCCESS;
}
#endif
