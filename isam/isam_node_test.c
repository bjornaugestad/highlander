#include "isam_node.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef CHECK_ISAM

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: %s (errno %d)\n", __func__, __LINE__, \
            #expr, errno); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

enum { PAGE = 4096 };
static const unsigned char leaf[PAGE] = {
    4,0,0,0, 1,0, 1,0, 0,0,0,0,0,0,0,0,
    0xfa,0,0xbc, 1,2,3,4,5,6,7,8
};
static const unsigned char branch[PAGE] = {
    4,0,0,0, 1,0, 1,2, 9,8,7,6,5,4,0,0,
    0xfa,0,0xbc, 8,7,6,5,4,3,0,0
};
static const unsigned char duplicates[PAGE] = {
    4,0,0,0, 1,0, 64,2, 9,8,7,6,5,4,0,0,
    0xfa,0,0xbc, 1,2,3,4,5,6,7,8, 8,7,6,5,4,3,0,0
};

static struct isam_schema *fixture(size_t k)
{
    struct isam_schema *s = isam_schema_new(SIZE_MAX, SIZE_MAX);
    CHECK(s != NULL);
    CHECK(isam_schema_add_primary(s, ISAM_INDEX_UNIQUE));
    for (uint32_t i = 2; i <= 64; i++) {
        uint32_t id;
        CHECK(isam_schema_add_index(s, ISAM_INDEX_DUPLICATES, &id));
        CHECK(id == i);
    }

    if (k != 0) {
        CHECK(isam_schema_add_index_part(s, 1, 0, k, ISAM_KEY_BYTES));
        CHECK(isam_schema_add_index_part(s, 64, 0, k, ISAM_KEY_BYTES));
    }

    return s;
}

static void reject(const struct isam_schema *s, uint32_t id,
    const unsigned char *src, size_t len, int error)
{
    struct isam_node out = { .count = 42, .final_child = 99 };
    unsigned char before[sizeof out];
    memcpy(before, &out, sizeof out);
    errno = 0;
    CHECK(!isam_node_decode(s, id, src, len, &out));
    CHECK(errno == error);
    CHECK(memcmp(&out, before, sizeof out) == 0);
}

static void reject_input(const struct isam_schema *s, uint32_t id,
    const struct isam_node *p, size_t len, int error)
{
    unsigned char page[PAGE], before[PAGE];
    memset(page, 0xa5, sizeof page);
    memcpy(before, page, sizeof page);
    errno = 0;
    CHECK(!isam_node_encode(s, id, p, page, len));
    CHECK(errno == error);
    CHECK(memcmp(page, before, sizeof page) == 0);
}

static void literal(const struct isam_schema *s, const unsigned char *expected)
{
    uint32_t id = expected[6];
    uint8_t level = expected[7];
    static const unsigned char key[] = { 0xfa, 0, 0xbc };
    struct isam_node p = {
        .count = 1, .level = level,
        .final_child = level ? UINT64_C(0x040506070809) : 0,
        .entries = {{
            .key = key,
            .record_id = expected == branch ? 0 : UINT64_C(0x0807060504030201),
            .child_id = level ? UINT64_C(0x030405060708) : 0
        }}
    };
    _Alignas(uint64_t) unsigned char buf[PAGE + 2];
    for (size_t offset = 0; offset <= 1; offset++) {
        memset(buf, 0xa5, sizeof buf);
        unsigned char *page = buf + offset;
        CHECK(isam_node_encode(s, id, &p, page, PAGE));
        CHECK(memcmp(page, expected, PAGE) == 0);
        CHECK(buf[offset + PAGE] == 0xa5 && (!offset || buf[0] == 0xa5));
        struct isam_node out;
        CHECK(isam_node_decode(s, id, page, PAGE, &out));
        CHECK(out.count == 1 && out.level == level);
        CHECK(out.final_child == p.final_child);
        CHECK(out.entries[0].key == page + 16);
        CHECK(out.entries[0].record_id == p.entries[0].record_id);
        CHECK(out.entries[0].child_id == p.entries[0].child_id);
    }

    reject_input(s, id, &p, PAGE - 1, ENOBUFS);
    reject(s, id, expected, PAGE - 1, EIO);
    reject(s, id, expected, 0, EIO);
    reject(s, id == 1 ? 64 : 1, expected, PAGE, EIO);
    const size_t offsets[] = { 0, 3, 5, 6, PAGE - 1 };
    for (size_t i = 0; i < sizeof offsets / sizeof offsets[0]; i++) {
        memcpy(buf, expected, PAGE);
        buf[offsets[i]] ^= 0xff;
        reject(s, id, buf, PAGE, EIO);
    }

    size_t end = expected == duplicates ? 35 : 27;
    memcpy(buf, expected, PAGE);
    buf[end] = 1;
    reject(s, id, buf, PAGE, EIO);
    for (size_t pos = 19; pos < end; pos += 8) {
        memcpy(buf, expected, PAGE);
        memset(buf + pos, 0, 8);
        reject(s, id, buf, PAGE, EIO);
    }

    memcpy(buf, expected, PAGE);
    memset(buf + 8, level ? 0 : 1, 8);
    reject(s, id, buf, PAGE, EIO);
    if (level) {
        for (unsigned char page = 1; page <= 2; page++) {
            memcpy(buf, expected, PAGE);
            memset(buf + 8, 0, 8);
            buf[8] = page;
            reject(s, id, buf, PAGE, EIO);
            memcpy(buf, expected, PAGE);
            memset(buf + end - 8, 0, 8);
            buf[end - 8] = page;
            reject(s, id, buf, PAGE, EIO);
            p.final_child = page;
            reject_input(s, id, &p, PAGE, EINVAL);
        }
    }

    p.final_child = level ? 0 : 1;
    reject_input(s, id, &p, PAGE, EINVAL);
}

static void full(size_t k, uint32_t id, uint8_t level, size_t count)
{
    struct isam_schema *s = fixture(k);
    unsigned char page[PAGE];
    unsigned char keys[4096] = {0};
    struct isam_node p = { .count = count, .level = level,
        .final_child = level ? 1000 : 0 };
    for (size_t i = 0; i < count; i++) {
        keys[i * k + k - 1] = (unsigned char)(i * 256 / count);
        p.entries[i].key = keys + i * k;
        p.entries[i].record_id = level && id == 1 ? 0 : i + 1;
        p.entries[i].child_id = level ? i + 100 : 0;
    }

    CHECK(isam_node_encode(s, id, &p, page, PAGE));
    CHECK(page[4] == count % 256 && page[5] == count / 256);
    struct isam_node out;
    CHECK(isam_node_decode(s, id, page, PAGE, &out));
    CHECK(out.count == count);
    for (size_t i = 0; i < count; i++) {
        CHECK(memcmp(out.entries[i].key, keys + i * k, k) == 0);
        CHECK(out.entries[i].record_id == p.entries[i].record_id);
        CHECK(out.entries[i].child_id == p.entries[i].child_id);
    }

    p.count++;
    reject_input(s, id, &p, PAGE, ENOSPC);
    page[4] = (unsigned char)(p.count % 256);
    page[5] = (unsigned char)(p.count / 256);
    reject(s, id, page, PAGE, EIO);
    page[4] = (unsigned char)(count % 256);
    page[5] = (unsigned char)(count / 256);
    size_t last = 16 + (count - 1) * (k + (level && id == 64 ? 16 : 8));
    memset(page + last + k, 0, 8);
    reject(s, id, page, PAGE, EIO);
    p.count--;
    p.entries[count - 1].record_id = 0;
    p.entries[count - 1].child_id = 0;
    reject_input(s, id, &p, PAGE, EINVAL);
    isam_schema_free(s);
}

static void route(const struct isam_node *p, const struct isam_index_def *d,
    const unsigned char *key, enum isam_bound bound, uint64_t id,
    uint64_t expected)
{
    uint64_t child = 0;
    CHECK(isam_node_route(p, d, key, bound, id, &child));
    if (child != expected) {
        fprintf(stderr, "bound=%d first byte=%u id=%" PRIu64
            " child=%" PRIu64 " expected=%" PRIu64 "\n",
            bound, (unsigned)key[0], id, child, expected);
        exit(EXIT_FAILURE);
    }
}

static void routing(void)
{
    struct isam_schema *s = fixture(1);
    const struct isam_index_def *d = isam_schema_get_index(s, 64);
    const unsigned char key = 20;
    struct isam_node p = {
        .level = 2, .count = 2, .final_child = 17,
        .entries = { { &key, 2, 31 }, { &key, 9, 7 } }
    };
    unsigned char page[PAGE];
    CHECK(isam_node_encode(s, 64, &p, page, PAGE));
    CHECK(isam_node_decode(s, 64, page, PAGE, &p));
    CHECK(isam_node_check_order(&p, d));
    route(&p, d, &key, ISAM_BOUND_LOWER, 0, 31);
    route(&p, d, &key, ISAM_BOUND_UPPER, 0, 17);
    route(&p, d, &key, ISAM_BOUND_PAIR, 2, 31);
    route(&p, d, &key, ISAM_BOUND_PAIR, 5, 7);
    route(&p, d, &key, ISAM_BOUND_PAIR, 9, 7);
    route(&p, d, &key, ISAM_BOUND_PAIR, 12, 17);

    /* The second ID starts after the header, first entry and key. */
    for (unsigned char id = 1; id <= 2; id++) {
        page[16 + 17 + 1] = id;
        CHECK(isam_node_decode(s, 64, page, PAGE, &p));
        CHECK(!isam_node_check_order(&p, d) && errno == EIO);
    }

    d = isam_schema_get_index(s, 1);
    unsigned char first = 10, second = 20;
    p.entries[0] = (struct isam_node_entry){ &first, 0, 31 };
    p.entries[1] = (struct isam_node_entry){ &second, 0, 7 };
    CHECK(isam_node_check_order(&p, d));
    for (unsigned char k = 0; k < 32; k++) {
        uint64_t lower = k <= 10 ? 31 : k <= 20 ? 7 : 17;
        uint64_t upper = k < 10 ? 31 : k < 20 ? 7 : 17;
        route(&p, d, &k, ISAM_BOUND_LOWER, 0, lower);
        route(&p, d, &k, ISAM_BOUND_UPPER, 0, upper);
        route(&p, d, &k, ISAM_BOUND_PAIR, UINT64_MAX, lower);
    }

    first = 20;
    CHECK(!isam_node_check_order(&p, d) && errno == EIO);
    first = 21;
    CHECK(!isam_node_check_order(&p, d) && errno == EIO);
    p.count = 0;
    CHECK(isam_node_check_order(&p, d));
    route(&p, d, &key, ISAM_BOUND_LOWER, 0, 17);
    route(&p, d, &key, ISAM_BOUND_UPPER, 0, 17);
    route(&p, d, &key, ISAM_BOUND_PAIR, 1, 17);
    isam_schema_free(s);
}

/* Linear oracle for a full internal page. Group ASC, score DESC,
 * four consecutive child maxima per logical key, then ascending ID. */
static void routing_model(void)
{
    struct isam_schema *s = isam_schema_new(2, 2);
    CHECK(s != NULL && isam_schema_add_primary(s, ISAM_INDEX_DUPLICATES));
    CHECK(isam_schema_add_index_part(s, 1, 0, 1, ISAM_KEY_BYTES));
    CHECK(isam_schema_add_index_part(s, 1, 1, 1,
        ISAM_KEY_UINT | ISAM_KEY_DESCENDING));
    const struct isam_index_def *d = isam_schema_get_index(s, 1);
    enum { N = 4080 / 18 };
    unsigned char keys[N][2];
    struct isam_node p = { .level = 1, .count = N, .final_child = 999 };
    for (size_t i = 0; i < N; i++) {
        keys[i][0] = (unsigned char)(i / 32);
        keys[i][1] = (unsigned char)(8 - i / 4 % 8);
        p.entries[i] = (struct isam_node_entry){
            keys[i], UINT64_C(0x100000000) + 2 * i, 500 - i
        };
    }

    unsigned char page[PAGE];
    CHECK(isam_node_encode(s, 1, &p, page, PAGE));
    CHECK(isam_node_decode(s, 1, page, PAGE, &p));
    CHECK(isam_node_check_order(&p, d));
    for (size_t i = 0; i < N; i++) {
        size_t first = 0;
        while (first < N && (keys[first][0] < keys[i][0] ||
            (keys[first][0] == keys[i][0] && keys[first][1] > keys[i][1])))
            first++;

        size_t end = first;
        while (end < N && !memcmp(keys[end], keys[i], 2))
            end++;

        route(&p, d, keys[i], ISAM_BOUND_LOWER, 0, 500 - first);
        route(&p, d, keys[i], ISAM_BOUND_UPPER, 0, end == N ? 999 : 500 - end);
        uint64_t id = UINT64_C(0x100000000) + 2 * i;
        route(&p, d, keys[i], ISAM_BOUND_PAIR, id, 500 - i);
        size_t next = i + 1;
        route(&p, d, keys[i], ISAM_BOUND_PAIR, id + 1,
            next == N ? 999 : 500 - next);
    }

    isam_schema_free(s);
}

static void new_median(void)
{
    struct isam_schema *s = fixture(1);
    const struct isam_index_def *d = isam_schema_get_index(s, 1);
    const unsigned char keys[] = {10, 20, 30};
    struct isam_node p = {
        .count = 2, .level = 2, .final_child = 73,
        .entries = { { keys, 0, 91 }, { keys + 2, 0, 48 } }
    };
    struct isam_node right;
    struct isam_node_entry incoming = { keys + 1, 0, 48 }, up;
    CHECK(isam_branch_split(&p, d, 1, incoming, 12, &right, &up));
    CHECK(p.count == 1 && right.count == 1);
    CHECK(p.final_child == 48 && right.final_child == 73);
    CHECK(up.key == keys + 1 && !up.record_id && !up.child_id);

    struct isam_node root = { .level = 3, .final_child = 4 };
    up.child_id = 4;
    CHECK(isam_branch_insert(&root, d, 0, up, 8));
    unsigned char page[PAGE];
    CHECK(isam_node_encode(s, 1, &root, page, PAGE));
    CHECK(isam_node_decode(s, 1, page, PAGE, &root));
    route(&root, d, keys + 1, ISAM_BOUND_LOWER, 0, 4);
    route(&root, d, keys + 1, ISAM_BOUND_UPPER, 0, 8);
    route(&p, d, keys + 1, ISAM_BOUND_LOWER, 0, 48);
    route(&right, d, keys + 2, ISAM_BOUND_LOWER, 0, 12);
    route(&right, d, keys + 2, ISAM_BOUND_UPPER, 0, 73);
    isam_schema_free(s);
}

static void bad_promotion(void)
{
    struct isam_schema *s = fixture(1);
    const struct isam_index_def *d = isam_schema_get_index(s, 64);
    const unsigned char k = 20;
    struct isam_node p = {
        .count = 2, .level = 1, .final_child = 17,
        .entries = { { &k, 2, 31 }, { &k, 9, 7 } }
    };
    struct isam_node_entry bad[] = {
        { &k, 5, 31 }, { &k, 2, 7 }, { &k, 9, 7 }, { &k, 10, 7 }
    };
    struct isam_node right = { .count = 42 };
    struct isam_node_entry up = { &k, 11, 12 };
    unsigned char before[sizeof p], other[sizeof right];
    memcpy(before, &p, sizeof p);
    memcpy(other, &right, sizeof right);
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        CHECK(!isam_branch_insert(&p, d, 1, bad[i], 8) && errno == EIO);
        CHECK(!isam_branch_split(&p, d, 1, bad[i], 8, &right, &up));
        CHECK(errno == EIO && !memcmp(before, &p, sizeof p));
        CHECK(!memcmp(other, &right, sizeof right));
        CHECK(up.key == &k && up.record_id == 11 && up.child_id == 12);
    }

    isam_schema_free(s);
}

static void check_entries(const struct isam_node *p,
    const struct isam_node_entry *expected, size_t count)
{
    CHECK(p->level == 2 && p->count == count);
    for (size_t i = 0; i < count; i++) {
        CHECK(p->entries[i].key == expected[i].key);
        CHECK(p->entries[i].record_id == expected[i].record_id);
        CHECK(p->entries[i].child_id == expected[i].child_id);
    }

    CHECK(p->final_child == expected[count].child_id);
}

/* Remove each child of a full branch against the original sequence. */
static void remove_positions(const struct isam_schema *s,
    const struct isam_node_entry *expected, size_t count, size_t stride)
{
    const struct isam_index_def *d = isam_schema_get_index(s, 1);
    struct isam_node original = {
        .level = 2, .count = count, .final_child = expected[count].child_id
    };
    memcpy(original.entries, expected, count * sizeof *expected);
    for (size_t pos = 0; pos <= count; pos++) {
        struct isam_node p = original;
        struct isam_node_entry up = expected[0];
        CHECK(isam_branch_remove(&p, pos, expected[pos].child_id, &up));
        CHECK(p.level == 2 && p.count == count - 1);
        for (size_t i = 0; i < count; i++) {
            const struct isam_node_entry *e = &expected[i < pos ? i : i + 1];
            if (i == p.count) {
                CHECK(p.final_child == e->child_id);
                break;
            }

            CHECK(p.entries[i].key == e->key);
            CHECK(p.entries[i].record_id == e->record_id);
            CHECK(p.entries[i].child_id == e->child_id);
        }

        CHECK(!up.child_id);
        if (pos == count) {
            CHECK(up.key == expected[count - 1].key);
            CHECK(up.record_id == expected[count - 1].record_id);
        } else {
            CHECK(!up.key && !up.record_id);
        }

        const struct isam_node_entry *slot = &p.entries[p.count];
        CHECK(!slot->key && !slot->record_id && !slot->child_id);
        CHECK(isam_node_check_order(&p, d));
        unsigned char page[PAGE];
        memset(page, 0xa5, PAGE);
        CHECK(isam_node_encode(s, 1, &p, page, PAGE));
        for (size_t i = 16 + p.count * stride; i < PAGE; i++)
            CHECK(page[i] == 0);

        /* The removed bound now fits strictly before its successor. */
        if (pos < p.count) {
            struct isam_node_entry sep = expected[pos];
            sep.child_id = expected[pos + 1].child_id;
            CHECK(isam_branch_lower(&p, d, pos, sep));
            CHECK(p.entries[pos].key == sep.key);
            CHECK(p.entries[pos].record_id == sep.record_id);
            CHECK(p.entries[pos].child_id == sep.child_id);
            CHECK(isam_node_check_order(&p, d));
        }
    }
}

static void branch_deletion(void)
{
    struct isam_schema *s = fixture(1);
    const struct isam_index_def *d = isam_schema_get_index(s, 64);
    const unsigned char key = 42;
    struct isam_node p = {
        .level = 1, .count = 2, .final_child = 13,
        .entries = { { &key, 4, 11 }, { &key, 9, 12 } }
    };
    struct isam_node_entry up = { &key, 7, 12 };
    unsigned char before[sizeof p];
    memcpy(before, &p, sizeof p);
    for (size_t i = 0; i <= p.count; i++) {
        CHECK(!isam_branch_remove(&p, i, 99, &up) && errno == EIO);
        CHECK(!memcmp(before, &p, sizeof p));
        CHECK(up.key == &key && up.record_id == 7 && up.child_id == 12);
    }

    struct isam_node_entry bad[] = {
        { &key, 7, 11 }, { &key, 4, 12 }, { &key, 9, 12 }, { &key, 10, 12 }
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        CHECK(!isam_branch_lower(&p, d, 1, bad[i]) && errno == EIO);
        CHECK(!memcmp(before, &p, sizeof p));
    }

    CHECK(isam_branch_lower(&p, d, 1, up));
    route(&p, d, &key, ISAM_BOUND_PAIR, 7, 12);
    route(&p, d, &key, ISAM_BOUND_PAIR, 8, 13);
    CHECK(isam_branch_remove(&p, 2, 13, &up));
    CHECK(up.key == &key && up.record_id == 7 && !up.child_id);
    CHECK(p.count == 1 && p.final_child == 12);
    CHECK(isam_branch_remove(&p, 0, 11, &up));
    CHECK(!p.count && p.final_child == 12 && !up.key);
    route(&p, d, &key, ISAM_BOUND_PAIR, 1, 12);
    unsigned char page[PAGE];
    CHECK(isam_node_encode(s, 64, &p, page, PAGE));
    CHECK(isam_branch_remove(&p, 0, 12, &up));
    CHECK(!p.count && !p.final_child && !up.key && !up.record_id && !up.child_id);
    reject_input(s, 64, &p, PAGE, EINVAL);

    const unsigned char keys[] = { 10, 20 };
    d = isam_schema_get_index(s, 1);
    p.count = 1;
    p.final_child = 15;
    p.entries[0] = (struct isam_node_entry){ keys + 1, 0, 14 };
    up = (struct isam_node_entry){ keys, 0, 14 };
    CHECK(isam_branch_lower(&p, d, 0, up));
    route(&p, d, keys, ISAM_BOUND_PAIR, 1, 14);
    route(&p, d, keys + 1, ISAM_BOUND_PAIR, 1, 15);
    CHECK(isam_node_encode(s, 1, &p, page, PAGE));
    CHECK(page[16] == 10);
    isam_schema_free(s);
}

/* Omit each separator and its right child from a known sequence.
 * Unique keys decrease in a DESC index. Duplicate keys all tie. */
static void branch_positions(size_t width, bool unique)
{
    struct isam_schema *s = isam_schema_new(width, width);
    CHECK(s != NULL && isam_schema_add_primary(s,
        unique ? ISAM_INDEX_UNIQUE : ISAM_INDEX_DUPLICATES));
    CHECK(isam_schema_add_index_part(s, 1, 0, width,
        unique ? ISAM_KEY_BYTES | ISAM_KEY_DESCENDING : ISAM_KEY_BYTES));
    const struct isam_index_def *d = isam_schema_get_index(s, 1);
    size_t capacity = 4080 / (width + (unique ? 8 : 16));
    unsigned char keys[4080 + 240] = {0};
    struct isam_node_entry expected[455];
    for (size_t i = 0; i <= capacity; i++) {
        if (unique) {
            keys[i * width] = (unsigned char)((capacity - i) / 256);
            keys[i * width + 1] = (unsigned char)((capacity - i) % 256);
        }

        expected[i] = (struct isam_node_entry){
            keys + i * width, unique ? 0 : UINT64_C(0x100000000) + i, 900 - i
        };
    }

    expected[capacity + 1].child_id = 1001;
    if (width == (unique ? 2 : 1))
        remove_positions(s, expected, capacity, width + (unique ? 8 : 16));

    struct isam_node p = { .level = 2 };
    for (size_t n = capacity - 1; n <= capacity; n++) {
        for (size_t pos = 0; pos <= n; pos++) {
            p.count = n;
            for (size_t i = 0; i < n; i++) {
                p.entries[i] = expected[i < pos ? i : i + 1];
                if (i == pos)
                    p.entries[i].child_id = expected[pos].child_id;
            }

            p.final_child = expected[pos == n ? n : n + 1].child_id;
            struct isam_node_entry sep = expected[pos];
            uint64_t child = expected[pos + 1].child_id;
            if (n < capacity) {
                CHECK(isam_branch_insert(&p, d, pos, sep, child));
                check_entries(&p, expected, n + 1);
                continue;
            }

            CHECK(!isam_branch_insert(&p, d, pos, sep, child));
            CHECK(errno == ENOSPC && p.count == n);
            struct isam_node right;
            struct isam_node_entry up;
            CHECK(isam_branch_split(&p, d, pos, sep, child, &right, &up));
            size_t mid = n / 2;
            check_entries(&p, expected, mid);
            CHECK(up.key == expected[mid].key && !up.child_id);
            CHECK(up.record_id == expected[mid].record_id);
            check_entries(&right, expected + mid + 1, n - mid);
            for (size_t i = mid; i < n; i++)
                CHECK(!p.entries[i].key && !p.entries[i].record_id &&
                    !p.entries[i].child_id);

            if (pos == mid) {
                unsigned char page[PAGE];
                CHECK(isam_node_encode(s, 1, &right, page, PAGE));
                CHECK(isam_node_decode(s, 1, page, PAGE, &right));
                CHECK(isam_node_check_order(&right, d));
                route(&right, d, expected[mid + 1].key, ISAM_BOUND_PAIR,
                    unique ? 1 : expected[mid + 1].record_id, child);
            }
        }
    }

    isam_schema_free(s);
}

int main(void)
{
    new_median();
    bad_promotion();
    for (size_t width = 1; width <= 240; width++) {
        branch_positions(width, false);
        if (width > 1)
            branch_positions(width, true);
    }

    puts("ISAM internal insert, split and promotion: OK");
    branch_deletion();
    puts("ISAM internal separator changes and child removal: OK");
    routing();
    routing_model();
    puts("ISAM internal node order and routing: OK");

    struct isam_schema *s = fixture(3);
    literal(s, leaf);
    literal(s, branch);
    literal(s, duplicates);
    struct isam_node p = {0}, out;
    unsigned char page[PAGE] = {4,0,0,0, 0,0, 1};
    reject(s, 1, page, PAGE, EIO);
    reject_input(s, 1, &p, PAGE, EINVAL);
    p.level = 1;
    p.final_child = 17;
    CHECK(isam_node_encode(s, 1, &p, page, PAGE));
    CHECK(isam_node_decode(s, 1, page, PAGE, &out));
    CHECK(out.count == 0 && out.level == 1 && out.final_child == 17);
    isam_schema_free(s);

    const size_t bad[] = { 0, 241, SIZE_MAX };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        s = fixture(bad[i]);
        int error = bad[i] ? E2BIG : EINVAL;
        reject_input(s, 1, &p, PAGE, error);
        reject(s, 1, page, PAGE, error);
        isam_schema_free(s);
    }

    for (size_t k = 1; k <= 240; k++) {
        full(k, 1, 0, 4080 / (k + 8));
        full(k, 64, 0, 4080 / (k + 8));
        full(k, 1, 1, 4080 / (k + 8));
        full(k, 64, 1, 4080 / (k + 16));
    }
    full(1, 64, 0, 453);
    full(8, 1, 0, 255);
    full(8, 1, 1, 255);
    full(8, 64, 1, 170);
    full(240, 64, 0, 16);
    full(240, 1, 1, 16);
    full(240, 64, 1, 15);
    puts("ISAM BTREE-1 node bytes, capacity and corruption: OK");
    return EXIT_SUCCESS;
}
#endif
