#include "isam_handle_internal.h"
#include "isam_test_file.h"
#include "isam.h"
#include "isam_codec.h"
#include "isam_bitset.h"
#include "isam_check_internal.h"
#include "isam_dat.h"
#include "isam_idx.h"
#include "isam_key.h"
#include "isam_env_internal.h"
#include "isam_file_internal.h"
#include "isam_io.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef CHECK_ISAM
static void check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "%s\n", message);
        exit(EXIT_FAILURE);
    }
}

static void check_open_error(struct isam_env *env, const char *path,
    int expected)
{
    status_t result = isam_env_bind(env, path);
    int cause = errno;
    check(result == failure, "expected environment open failure");
    check(cause == expected, "unexpected environment errno");
}

static void check_env(void)
{
    char directory[] = "./isam-env-XXXXXX";
    char filename[] = "./isam-file-XXXXXX";
    check(mkdtemp(directory) != NULL, "mkdtemp failed");
    int fd = mkstemp(filename);
    check(fd >= 0, "mkstemp failed");
    check(close(fd) == 0, "close failed");

    struct isam_env *first = isam_env_new();
    struct isam_env *second = isam_env_new();
    check(first != NULL, "first env is NULL");
    check(second != NULL && second != first, "invalid second env");
    check(isam_env_bind(first, ".") == success, "open first env");
    check_open_error(second, filename, ENOTDIR);
    check(isam_env_bind(second, directory) == success, "open second env");
    check(isam_env_unbind(second) == success, "close second env");
    check(rmdir(directory) == 0, "rmdir failed");
    check_open_error(second, directory, ENOENT);
    check_open_error(second, ".", EBUSY);
    check(isam_env_unbind(first) == success, "close first env");
    check(isam_env_bind(second, ".") == success, "reopen second env");
    check(isam_env_unbind(second) == success, "close reopened env");
    isam_env_free(second);

    status_t result = isam_check(first, filename);
    check(result == failure && errno == EIO, "empty check file");
    check(unlink(filename) == 0, "unlink failed");
    result = isam_check(first, filename);
    check(result == failure && errno == ENOENT, "missing check file");
    isam_env_free(first);
    puts("ISAM environment lifecycle and path validation: OK");
    puts("ISAM check path validation: OK");
}

static void check_schema(void)
{
    struct isam_schema *p = isam_schema_new(32, 32);
    struct isam_schema *other = isam_schema_new(16, 128);
    check(p != NULL && other != NULL, "allocate schemas");
    check(p != other, "independent schemas");
    check(isam_schema_get_min_len(p) == 32, "fixed min length");
    check(isam_schema_get_max_len(p) == 32, "fixed max length");
    check(isam_schema_get_min_len(other) == 16, "variable min length");
    check(isam_schema_get_max_len(other) == 128, "variable max length");
    isam_schema_free(other);
    isam_schema_free(p);
    puts("ISAM schema lifecycle and record lengths: OK");
}

static void check_schema_indexes(void)
{
    struct isam_schema *p = isam_schema_new(32, 32);
    struct isam_schema *other = isam_schema_new(32, 32);
    check(p != NULL && other != NULL, "allocate index schemas");
    const struct isam_index_def *indexes[ISAM_MAX_INDEXES + 1];

    for (uint32_t i = 1; i <= ISAM_MAX_INDEXES; i++) {
        check(isam_schema_get_index(p, i) == NULL,
            "empty index slot");
        check(isam_schema_get_index(other, i) == NULL,
            "empty independent index slot");
    }

    for (uint32_t i = 2; i <= ISAM_MAX_INDEXES; i++) {
        uint32_t flags = i % 2 == 0 ? ISAM_INDEX_UNIQUE :
            ISAM_INDEX_DUPLICATES;
        uint32_t id = 0;
        check(isam_schema_add_index(p, flags, &id) == success,
            "add index");
        check(id == i, "index ID");
        indexes[i] = isam_schema_get_index(p, id);
        check(indexes[i] != NULL, "index pointer");
        for (size_t j = 2; j < i; j++)
            check(indexes[i] != indexes[j], "distinct index pointers");

        check(isam_schema_get_index(p, i) == indexes[i],
            "index lookup");
        check(isam_index_def_get_flags(indexes[i]) == flags, "index flags");
    }

    uint32_t id = UINT32_MAX;
    status_t result = isam_schema_add_index(p, ISAM_INDEX_UNIQUE, &id);
    check(result == failure && errno == ENOSPC, "index capacity");
    check(id == UINT32_MAX, "index ID changed on failure");

    check(ISAM_INDEX_PHYSICAL == 0 && ISAM_INDEX_PRIMARY == 1 &&
        ISAM_MAX_INDEXES == 64, "index ID boundaries");
    check(isam_schema_get_index(p, ISAM_INDEX_PRIMARY) == NULL,
        "secondary indexes leave primary slot free");
    check(isam_schema_add_primary(p, ISAM_INDEX_DUPLICATES) == success,
        "primary after all secondaries");
    const struct isam_index_def *primary = isam_schema_get_index(p, 1);
    check(primary != NULL, "primary lookup");
    check(isam_schema_add_index_part(p, ISAM_INDEX_PRIMARY, 0, 4,
        ISAM_KEY_UINT) == success, "primary key part");
    result = isam_schema_add_primary(p, ISAM_INDEX_UNIQUE);
    check(result == failure && errno == EEXIST, "duplicate primary");
    check(isam_schema_get_index(p, 1) == primary &&
        isam_index_def_get_flags(primary) == ISAM_INDEX_DUPLICATES &&
        isam_index_def_get_nparts(primary) == 1, "preserve primary");
    check(isam_schema_add_index_part(p, ISAM_MAX_INDEXES, 0, 1,
        ISAM_KEY_BYTES) == success, "last secondary key part");

    for (uint32_t i = 2; i <= ISAM_MAX_INDEXES; i++) {
        uint32_t flags = i % 2 == 0 ? ISAM_INDEX_UNIQUE :
            ISAM_INDEX_DUPLICATES;
        check(isam_schema_get_index(p, i) == indexes[i],
            "stable index");
        check(isam_index_def_get_flags(indexes[i]) == flags,
            "stable index flags");
        check(isam_schema_get_index(other, i) == NULL,
            "independent schema");
    }

    check(isam_schema_add_primary(other, ISAM_INDEX_UNIQUE) == success,
        "primary before secondaries");
    check(isam_schema_add_index(other, ISAM_INDEX_DUPLICATES,
        &id) == success, "add independent index");
    const struct isam_index_def *index = isam_schema_get_index(other, id);
    check(id == 2 && index != NULL && index != indexes[2],
        "independent index ID and pointer");
    check(isam_schema_get_index(other, 2) == index,
        "independent index lookup");
    isam_schema_free(p);
    check(isam_index_def_get_flags(index) == ISAM_INDEX_DUPLICATES,
        "independent index lifetime");
    isam_schema_free(other);
    puts("ISAM schema indexes and capacity: OK");
}

static void check_integer_order(size_t width, uint32_t type,
    uint32_t order, bool descending)
{
    assert(width == 1 || width == 2 || width == 4 || width == 8);
    assert(type == ISAM_KEY_UINT || type == ISAM_KEY_SINT);
    assert(order == 0 || order == ISAM_KEY_BIG_ENDIAN ||
        order == ISAM_KEY_LITTLE_ENDIAN);

    struct isam_schema *p = isam_schema_new(width, width);
    check(p != NULL, "integer comparison schema");
    check(isam_schema_add_primary(p, ISAM_INDEX_UNIQUE) == success,
        "integer comparison primary");
    uint32_t flags = type | order;
    if (descending)
        flags |= ISAM_KEY_DESCENDING;

    check(isam_schema_add_index_part(p, ISAM_INDEX_PRIMARY, 0, width,
        flags) == success, "integer comparison part");
    const struct isam_index_def *index =
        isam_schema_get_index(p, ISAM_INDEX_PRIMARY);
    check(index != NULL, "integer comparison index");
    const struct isam_key_part *part = isam_index_def_get_part(index, 0);
    const uint16_t one = 1;
    unsigned char first;
    memcpy(&first, &one, 1);
    if (order == 0)
        order = first == 1 ? ISAM_KEY_LITTLE_ENDIAN : ISAM_KEY_BIG_ENDIAN;

    check(part->key_type == type && part->byte_order == order &&
        part->descending == descending, "resolved integer definition");

    /* Increasing unsigned bit patterns. Rotate at the sign bit for
     * signed order. Start at offset one to exercise unaligned loads. */
    const uint64_t sign = UINT64_C(1) << (width * 8 - 1);
    const uint64_t mask = sign | (sign - 1);
    const uint64_t bits[] = {
        0, 1, width == 1 ? 2 : 255, width == 1 ? 3 : 256,
        sign - 1, sign, sign + 1, mask - 1, mask
    };
    enum { count = sizeof bits / sizeof bits[0] };
    _Alignas(uint64_t) unsigned char values[count][16] = {0};
    for (size_t i = 0; i < count; i++) {
        size_t pos = type == ISAM_KEY_UINT ? i : (i + 5) % count;
        for (size_t j = 0; j < width; j++) {
            size_t offset = order == ISAM_KEY_BIG_ENDIAN ? width - j : j + 1;
            values[i][offset] = (unsigned char)(bits[pos] >> (8 * j));
        }
    }

    for (size_t i = 0; i < count; i++) {
        for (size_t j = 0; j < count; j++) {
            int expected = (i > j) - (i < j);
            int result = isam_key_part_compare(part,
                values[i] + 1, values[j] + 1);
            check(result == (descending ? -expected : expected),
                "integer order matrix");
        }
    }

    isam_schema_free(p);
}

static void check_key_comparison(void)
{
    const unsigned char a[] = {0x41, 0, 0x7f};
    const unsigned char b[] = {0x41, 0, 0x80};
    const unsigned char c[] = {0x41, 0, 0xff};
    check(isam_compare_bytes(a, 0, b, 0) == 0, "empty byte keys");
    check(isam_compare_bytes(a, 2, b, 2) == 0, "equal byte prefixes");
    check(isam_compare_bytes(a, 2, b, 3) == -1, "shorter prefix first");
    check(isam_compare_bytes(a, 3, b, 2) == 1, "longer prefix last");
    check(isam_compare_bytes(a, 3, c, 3) == -1, "unsigned byte order");
    struct isam_key_part part = {
        .part_len = sizeof a,
        .key_type = ISAM_KEY_BYTES
    };
    check(isam_key_part_compare(&part, a, b) == -1 &&
        isam_key_part_compare(&part, b, c) == -1 &&
        isam_key_part_compare(&part, a, c) == -1, "byte transitivity");
    part.descending = true;
    check(isam_key_part_compare(&part, a, c) == 1 &&
        isam_key_part_compare(&part, c, a) == -1 &&
        isam_key_part_compare(&part, b, b) == 0, "descending bytes");

    const unsigned char x[] = {0, 1};
    const unsigned char y[] = {1, 0};
    struct isam_key_part integer = {
        .part_len = sizeof x,
        .key_type = ISAM_KEY_UINT,
        .byte_order = ISAM_KEY_BIG_ENDIAN
    };
    check(isam_key_part_compare(&integer, x, y) == -1, "big endian 1 < 256");
    integer.byte_order = ISAM_KEY_LITTLE_ENDIAN;
    check(isam_key_part_compare(&integer, x, y) == 1, "little endian 256 > 1");

    const uint32_t orders[] = {0, ISAM_KEY_BIG_ENDIAN, ISAM_KEY_LITTLE_ENDIAN};
    for (size_t i = 0; i < sizeof orders / sizeof orders[0]; i++) {
        for (size_t width = 1; width <= 8; width *= 2) {
            check_integer_order(width, ISAM_KEY_UINT, orders[i], false);
            check_integer_order(width, ISAM_KEY_UINT, orders[i], true);
            check_integer_order(width, ISAM_KEY_SINT, orders[i], false);
            check_integer_order(width, ISAM_KEY_SINT, orders[i], true);
        }
    }

    puts("ISAM byte and integer key part comparisons: OK");
}

struct text_probe {
    const void *a;
    const void *b;
    size_t alen;
    size_t blen;
    int weight;
    int error;
    size_t calls;
};

static status_t probe_text(void *context, const void *a, size_t alen,
    const void *b, size_t blen, int *out_result)
{
    assert(context != NULL && a != NULL && b != NULL);
    assert(out_result != NULL);

    struct text_probe *p = context;
    check(a == p->a && alen == p->alen, "left text span");
    check(b == p->b && blen == p->blen, "right text span");
    p->calls++;
    *out_result = p->weight;
    if (p->error != 0)
        return fail(p->error);

    return success;
}

static void check_text_comparison(void)
{
    const unsigned char a[] = { 'A', 0, 'x' };
    const unsigned char b[] = { 'a', 0, 'x', 'y' };
    struct text_probe probe = { .a = a, .b = b };
    const struct isam_collation rule = { .compare = probe_text,
        .context = &probe };
    const struct {
        size_t alen;
        size_t blen;
        int weight;
        int sign;
    } cases[] = {
        { 0, 0, 0, 0 },
        { 0, 1, INT_MIN, -1 },
        { 1, 0, INT_MAX, 1 },
        { 1, 1, 0, 0 },
        { 3, 4, -17, -1 },
        { 3, 2, 29, 1 }
    };

    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        probe.alen = cases[i].alen;
        probe.blen = cases[i].blen;
        probe.weight = cases[i].weight;
        for (size_t j = 0; j < 2; j++) {
            bool descending = j != 0;
            int expected = descending ? -cases[i].sign : cases[i].sign;
            int result = 42;
            probe.calls = 0;
            probe.error = 0;
            check(isam_compare_text(&rule, a, probe.alen, b, probe.blen,
                descending, &result) && result == expected &&
                probe.calls == 1, "text ordering and direction");

            probe.error = EILSEQ;
            result = 42;
            errno = 0;
            check(!isam_compare_text(&rule, a, probe.alen, b, probe.blen,
                descending, &result) && errno == EILSEQ && result == 42 &&
                probe.calls == 2, "text error preserves output");
        }
    }

    puts("ISAM text comparison, direction and callback errors: OK");
}

static void check_composite_bounds(void)
{
    const size_t len = ISAM_MAX_KEY_PARTS;
    struct isam_schema *p = isam_schema_new(len, len);
    check(p != NULL, "comparison boundary schema");
    check(isam_schema_add_primary(p, ISAM_INDEX_UNIQUE) == success,
        "comparison boundary primary");
    const struct isam_index_def *index =
        isam_schema_get_index(p, ISAM_INDEX_PRIMARY);
    check(index != NULL, "comparison boundary definition");
    unsigned char a[ISAM_MAX_KEY_PARTS + 1] = {0};
    unsigned char b[sizeof a] = {0};
    int result = 99;
    check(!isam_key_compare(index, a, 0, b, 0, &result) &&
        errno == EINVAL && result == 99, "empty definition");

    for (size_t i = 0; i < len; i++) {
        uint32_t type = ISAM_KEY_BYTES;
        if (i == len - 1)
            type |= ISAM_KEY_DESCENDING;

        check(isam_schema_add_index_part(p, ISAM_INDEX_PRIMARY, i, 1,
            type) == success, "comparison boundary part");
    }

    b[len - 1] = 1;
    check(isam_key_compare(index, a, len, b, len, &result) &&
        result == 1, "last part decides descending");
    check(isam_key_compare(index, a, len, a, len, &result) &&
        result == 0, "same key object");

    b[0] = 1;
    check(isam_key_compare(index, a, len, b, len, &result) &&
        result == -1, "first part wins over last");
    result = 99;
    for (size_t n = 0; n <= sizeof a; n++) {
        if (n == len)
            continue;

        check(!isam_key_compare(index, a, n, b, len, &result) &&
            errno == EINVAL && result == 99, "invalid left length");
        check(!isam_key_compare(index, a, len, b, n, &result) &&
            errno == EINVAL && result == 99, "invalid right length");
    }

    isam_schema_free(p);
}

static void check_composite_order(unsigned directions)
{
    assert(directions < 8);

    /* Values in increasing order, independent of the library codec.
     * The record contains a non-key byte, score, serial and category.
     * The extracted key puts category first. */
    static const unsigned char category[][3] = {
        {'A', 0, 0x7f}, {'A', 0, 0x80}, {'B', 0, 0}
    };
    static const unsigned char score[][2] = {
        {0x80, 0}, {0xff, 0xff}, {0, 0}, {0x7f, 0xff}
    };
    static const unsigned char serial[][4] = {
        {0xff, 0, 0, 0}, {0, 1, 0, 0}, {0xff, 0xff, 0xff, 0xff}
    };
    enum { count = 3 * 4 * 3 + 1, key_len = 9 };
    unsigned char keys[count][key_len];
    size_t rank[count];
    int order[count][count];
    struct isam_schema *p = isam_schema_new(10, 10);
    check(p != NULL, "composite comparison schema");
    check(isam_schema_add_primary(p, ISAM_INDEX_DUPLICATES) == success,
        "composite comparison primary");
    const uint32_t id = ISAM_INDEX_PRIMARY;
    const uint32_t desc = ISAM_KEY_DESCENDING;
    check(isam_schema_add_index_part(p, id, 7, 3,
        ISAM_KEY_BYTES | (directions & 1 ? desc : 0)) == success,
        "comparison category");
    check(isam_schema_add_index_part(p, id, 1, 2,
        ISAM_KEY_SINT | ISAM_KEY_BIG_ENDIAN | (directions & 2 ? desc : 0))
        == success, "comparison score");
    check(isam_schema_add_index_part(p, id, 3, 4,
        ISAM_KEY_UINT | ISAM_KEY_LITTLE_ENDIAN | (directions & 4 ? desc : 0))
        == success, "comparison serial");
    const struct isam_index_def *index = isam_schema_get_index(p, id);
    check(index != NULL && isam_index_def_get_key_len(index) == key_len,
        "comparison key length");

    /* The last record repeats the first tuple with another payload. */
    for (size_t i = 0; i < count; i++) {
        size_t x = i / 12 % 3;
        size_t y = i / 3 % 4;
        size_t z = i % 3;
        unsigned char record[10] = {0};
        record[0] = i == count - 1;
        memcpy(record + 7, category[x], 3);
        memcpy(record + 1, score[y], 2);
        memcpy(record + 3, serial[z], 4);
        check(isam_key_extract(index, record, sizeof record, keys[i],
            key_len) == success, "extract tuple");
        rank[i] = (directions & 1 ? 2 - x : x) * 12 +
            (directions & 2 ? 3 - y : y) * 3 + (directions & 4 ? 2 - z : z);
    }

    unsigned char saved[sizeof keys];
    memcpy(saved, keys, sizeof keys);
    for (size_t i = 0; i < count; i++) {
        for (size_t j = 0; j < count; j++) {
            int expected = (rank[i] > rank[j]) - (rank[i] < rank[j]);
            check(isam_key_compare(index, keys[i], key_len, keys[j],
                key_len, &order[i][j]) == success, "compare tuple");
            if (order[i][j] != expected) {
                fprintf(stderr, "directions=%u i=%zu j=%zu got=%d want=%d\n",
                    directions, i, j, order[i][j], expected);
                exit(EXIT_FAILURE);
            }
        }
    }

    check(memcmp(saved, keys, sizeof keys) == 0, "immutable keys");
    for (size_t i = 0; i < count; i++) {
        check(order[i][i] == 0, "reflexive comparison");
        for (size_t j = 0; j < count; j++) {
            check(order[i][j] == -order[j][i], "opposite signs");
            for (size_t k = 0; k < count; k++) {
                if (order[i][j] <= 0 && order[j][k] <= 0)
                    check(order[i][k] <= 0, "transitive order");

                if (order[i][j] == 0)
                    check(order[i][k] == order[j][k], "consistent ties");
            }
        }
    }

    isam_schema_free(p);
}

static void check_composite_keys(void)
{
    check_composite_bounds();
    for (unsigned i = 0; i < 8; i++)
        check_composite_order(i);

    puts("ISAM composite key comparison and ordering laws: OK");
}

static void check_key_length(void)
{
    struct isam_schema *p = isam_schema_new(SIZE_MAX, SIZE_MAX);
    check(p != NULL, "allocate large schema");
    check(isam_schema_add_primary(p, ISAM_INDEX_UNIQUE) == success,
        "large primary");
    const uint32_t id = ISAM_INDEX_PRIMARY;
    const struct isam_index_def *index = isam_schema_get_index(p, id);
    check(index != NULL && isam_index_def_get_key_len(index) == 0,
        "empty key length");
    check(isam_schema_add_index_part(p, id, 0, SIZE_MAX - 1,
        ISAM_KEY_BYTES) == success, "large first part");
    status_t result = isam_schema_add_index_part(p, id, 0, 2, ISAM_KEY_UINT);
    check(result == failure && errno == EOVERFLOW, "key length overflow");
    check(isam_index_def_get_nparts(index) == 1 &&
        isam_index_def_get_key_len(index) == SIZE_MAX - 1,
        "overflow preserves key definition");
    check(isam_schema_add_index_part(p, id, 0, 1, ISAM_KEY_UINT) == success,
        "extend key after rejected part");
    check(isam_index_def_get_key_len(index) == SIZE_MAX, "exact SIZE_MAX");
    isam_schema_free(p);
}

static void check_key_extraction(void)
{
    struct isam_schema *p = isam_schema_new(8, 16);
    check(p != NULL, "allocate extraction schema");
    const uint32_t id = ISAM_INDEX_PRIMARY;
    check(isam_schema_add_primary(p, ISAM_INDEX_UNIQUE) == success,
        "extraction primary");
    check(isam_schema_add_index_part(p, id, 5, 2, ISAM_KEY_BYTES) &&
        isam_schema_add_index_part(p, id, 0, 3, ISAM_KEY_BYTES),
        "noncontiguous parts");
    const struct isam_index_def *index = isam_schema_get_index(p, id);
    check(index != NULL && isam_index_def_get_key_len(index) == 5,
        "composite key length");
    unsigned char short_key[] = "abcde";
    check(!isam_key_extract(index, "ABC", 3, short_key, sizeof short_key)
        && errno == EINVAL, "offset beyond source");
    check(memcmp(short_key, "abcde", sizeof short_key) == 0,
        "out-of-range offset leaves key intact");
    unsigned char key[6] = {0, 0, 0, 0, 0, 0xff};
    check(isam_key_extract(index, "ABCDEFGH", 8, key, sizeof key) == success,
        "extract in descriptor order");
    check(memcmp(key, "FGABC", 5) == 0 && key[5] == 0xff,
        "key and untouched suffix");
    check(isam_key_extract(index, "ABCxyFGzmore", 12, key, 5) == success &&
        memcmp(key, "FGABC", 5) == 0, "ignore gaps and variable tail");
    check(isam_key_extract(index, "ABCDEFXH", 8, key, 5) == success &&
        memcmp(key, "FXABC", 5) == 0, "selected byte changes key");

    uint32_t other;
    check(isam_schema_add_index(p, ISAM_INDEX_DUPLICATES, &other) == success,
        "second extraction index");
    check(isam_schema_add_index_part(p, other, 1, 4,
        ISAM_KEY_SINT | ISAM_KEY_DESCENDING) &&
        isam_schema_add_index_part(p, other, 3, 2, ISAM_KEY_UINT) &&
        isam_schema_add_index_part(p, other, 6, 2, ISAM_KEY_BYTES),
        "unaligned overlapping parts");
    const struct isam_index_def *second = isam_schema_get_index(p, other);
    check(second != NULL && isam_index_def_get_key_len(second) == 8,
        "count overlapping bytes twice");
    const unsigned char src[] = {1, 0x80, 0, 3, 0xff, 5, 0, ' '};
    const unsigned char expected[] = {0x80, 0, 3, 0xff, 3, 0xff, 0, ' '};
    unsigned char dest[sizeof expected];
    check(isam_key_extract(second, src, sizeof src, dest, sizeof dest) ==
        success && memcmp(dest, expected, sizeof dest) == 0,
        "raw integer bytes, embedded zeros and trailing blank");
    check(isam_index_def_get_key_len(index) == 5, "independent key length");
    isam_schema_free(p);
}

static void check_key_bounds(void)
{
    struct isam_schema *p = isam_schema_new(2, 2);
    check(p != NULL, "allocate boundary schema");
    const uint32_t id = ISAM_INDEX_PRIMARY;
    check(isam_schema_add_primary(p, ISAM_INDEX_DUPLICATES) == success,
        "boundary primary");
    const struct isam_index_def *index = isam_schema_get_index(p, id);
    check(index != NULL, "boundary definition");
    unsigned char dest[ISAM_MAX_KEY_PARTS];
    unsigned char expected[sizeof dest];
    memset(expected, 0xcc, sizeof expected);
    memcpy(dest, expected, sizeof dest);
    check(!isam_key_extract(index, "AB", 2, dest, sizeof dest) &&
        errno == EINVAL, "incomplete definition");
    for (size_t i = 0; i < ISAM_MAX_KEY_PARTS; i++) {
        uint64_t offset = i == ISAM_MAX_KEY_PARTS - 1 ? 1 : 0;
        check(isam_schema_add_index_part(p, id, offset, 1, ISAM_KEY_BYTES)
            == success, "fill key parts");
    }

    check(isam_index_def_get_key_len(index) == sizeof dest, "full length");
    check(!isam_schema_add_index_part(p, id, 0, 2, ISAM_KEY_UINT) &&
        errno == ENOSPC, "reject extra part");
    check(isam_index_def_get_key_len(index) == sizeof dest,
        "capacity failure preserves key length");
    check(!isam_key_extract(index, "A", 1, dest, sizeof dest) &&
        errno == EINVAL, "missing final byte");
    check(memcmp(dest, expected, sizeof dest) == 0, "no partial prefix");
    check(!isam_key_extract(index, "AB", 2, dest, sizeof dest - 1) &&
        errno == ENOBUFS, "short key buffer");
    check(memcmp(dest, expected, sizeof dest) == 0, "short buffer unchanged");
    memset(expected, 'A', sizeof expected);
    expected[sizeof expected - 1] = 'B';
    check(isam_key_extract(index, "AB", 2, dest, sizeof dest) == success &&
        memcmp(dest, expected, sizeof dest) == 0, "retry all key parts");
    isam_schema_free(p);
    puts("ISAM composite key extraction and bounds: OK");
}

static void check_schema_key_directions(void)
{
    struct isam_schema *p = isam_schema_new(16, 16);
    check(p != NULL, "allocate direction schema");
    check(isam_schema_add_primary(p, ISAM_INDEX_UNIQUE) == success,
        "direction primary");

    uint32_t id;
    check(isam_schema_add_index(p, ISAM_INDEX_DUPLICATES, &id) == success,
        "direction secondary");
    const uint32_t types[] = {ISAM_KEY_BYTES, ISAM_KEY_UINT, ISAM_KEY_SINT};
    const size_t count = sizeof types / sizeof types[0];

    for (size_t i = 0; i < count; i++) {
        uint32_t desc = types[i] | ISAM_KEY_DESCENDING;
        check(isam_schema_add_index_part(p, ISAM_INDEX_PRIMARY, i * 4, 4,
            i == 1 ? desc : types[i]) == success, "primary ASC DESC ASC");
        check(isam_schema_add_index_part(p, id, i * 4, 4,
            i == 1 ? types[i] : desc) == success, "secondary DESC ASC DESC");
    }

    const struct isam_index_def *primary =
        isam_schema_get_index(p, ISAM_INDEX_PRIMARY);
    const struct isam_index_def *secondary = isam_schema_get_index(p, id);
    check(primary != NULL && secondary != NULL, "direction indexes");
    for (size_t i = 0; i < count; i++) {
        const struct isam_key_part *a = isam_index_def_get_part(primary, i);
        const struct isam_key_part *b = isam_index_def_get_part(secondary, i);
        check(a->key_type == types[i] && b->key_type == types[i],
            "preserve base type");
        check(a->descending == (i == 1), "primary direction");
        check(b->descending == (i != 1), "secondary direction");
        if (types[i] == ISAM_KEY_BYTES)
            check(a->byte_order == 0 && b->byte_order == 0, "raw byte order");
    }

    isam_schema_free(p);
    puts("ISAM independent key part directions: OK");
}

static void check_schema_index_parts(void)
{
    struct isam_schema *p = isam_schema_new(64, 128);
    check(p != NULL, "allocate key part schema");

    uint32_t id;
    uint32_t other_id;
    check(isam_schema_add_index(p, ISAM_INDEX_UNIQUE, &id) == success,
        "add composite index");
    check(isam_schema_add_index(p, ISAM_INDEX_DUPLICATES, &other_id)
        == success, "add second composite index");
    const struct isam_schema *schema = p;
    const struct isam_index_def *index = isam_schema_get_index(schema, id);
    const struct isam_index_def *other =
        isam_schema_get_index(schema, other_id);
    check(index != NULL && other != NULL, "get composite indexes");
    check(isam_index_def_get_nparts(index) == 0, "empty composite index");
    check(isam_index_def_get_nparts(other) == 0, "empty second index");

    const struct isam_key_part parts[] = {
        {0, 4, ISAM_KEY_UINT, false, 0},
        {4, 5, ISAM_KEY_BYTES, false, 0},
        {9, 8, ISAM_KEY_SINT, false, 0},
        {17, 2, ISAM_KEY_UINT, false, 0},
        {19, 1, ISAM_KEY_SINT, false, 0},
        {20, 1, ISAM_KEY_BYTES, false, 0},
        {21, 1, ISAM_KEY_BYTES, false, 0},
        {22, 1, ISAM_KEY_BYTES, false, 0},
        {23, 1, ISAM_KEY_BYTES, false, 0},
        {24, 1, ISAM_KEY_BYTES, false, 0},
        {25, 1, ISAM_KEY_BYTES, false, 0},
        {26, 1, ISAM_KEY_BYTES, false, 0},
        {27, 1, ISAM_KEY_BYTES, false, 0},
        {28, 1, ISAM_KEY_BYTES, false, 0},
        {29, 1, ISAM_KEY_BYTES, false, 0},
        {63, 1, ISAM_KEY_BYTES, true, 0}
    };
    check(sizeof parts / sizeof parts[0] == ISAM_MAX_KEY_PARTS,
        "key part fixture size");
    const struct isam_key_part *first = NULL;
    for (size_t i = 0; i < ISAM_MAX_KEY_PARTS; i++) {
        uint32_t type = parts[i].key_type;
        if (parts[i].descending)
            type |= ISAM_KEY_DESCENDING;

        check(isam_schema_add_index_part(p, id, parts[i].record_offset,
            parts[i].part_len, type) == success,
            "append key part");
        check(isam_index_def_get_nparts(index) == i + 1, "key part count");
        const struct isam_key_part *part =
            isam_index_def_get_part(index, i);
        check(part != NULL, "get appended key part");
        if (i == 0)
            first = part;

        check(isam_index_def_get_part(index, 0) == first,
            "stable key part pointer");
    }

    status_t result = isam_schema_add_index_part(p, id, 0, 4,
        ISAM_KEY_UINT);
    check(result == failure && errno == ENOSPC, "key part capacity");
    check(isam_index_def_get_nparts(index) == ISAM_MAX_KEY_PARTS,
        "key part count unchanged on failure");
    for (size_t i = 0; i < ISAM_MAX_KEY_PARTS; i++) {
        const struct isam_key_part *part =
            isam_index_def_get_part(index, i);
        check(part != NULL, "get key part");
        check(part->record_offset == parts[i].record_offset,
            "key part offset");
        check(part->part_len == parts[i].part_len, "key part length");
        check(part->key_type == parts[i].key_type, "key part type");
        check(part->descending == parts[i].descending, "key part order");
    }

    check(isam_index_def_get_nparts(other) == 0, "independent key parts");
    check(isam_schema_add_index_part(p, other_id, 0, 64, ISAM_KEY_BYTES)
        == success, "key part spans minimum record");
    check(isam_index_def_get_nparts(other) == 1, "second key part count");
    const struct isam_key_part *part = isam_index_def_get_part(other, 0);
    check(part != NULL && part->record_offset == 0 && part->part_len == 64
        && part->key_type == ISAM_KEY_BYTES, "second key part");
    check(isam_index_def_get_nparts(index) == ISAM_MAX_KEY_PARTS,
        "first index unchanged");
    isam_schema_free(p);
    puts("ISAM composite key parts and capacity: OK");
}

struct io_fixture {
    unsigned char bytes[8];
    size_t transfer;
    int error;
    size_t calls;
    off_t file_size;
};

static status_t fixture_read_at(
    void *context,
    int fd,
    off_t offset,
    void *dest,
    size_t destsize,
    size_t *out_nread)
{
    assert(context != NULL);
    assert(dest != NULL);
    assert(destsize > 0);
    assert(out_nread != NULL);

    struct io_fixture *p = context;
    check(fd == 12345, "read file descriptor");
    check(offset == INT64_C(0x200000002), "read offset");
    check(destsize == sizeof p->bytes, "read capacity");
    p->calls++;
    if (p->error != 0) {
        *out_nread = 0;
        return fail(p->error);
    }

    memcpy(dest, p->bytes, p->transfer);
    *out_nread = p->transfer;
    return success;
}

static status_t fixture_write_at(
    void *context,
    int fd,
    off_t offset,
    const void *src,
    size_t srclen,
    size_t *out_nwritten)
{
    assert(context != NULL);
    assert(src != NULL);
    assert(srclen > 0);
    assert(out_nwritten != NULL);

    struct io_fixture *p = context;
    check(fd == 12345, "write file descriptor");
    check(offset == INT64_C(0x200000002), "write offset");
    check(srclen == sizeof p->bytes, "write length");
    p->calls++;
    if (p->error != 0) {
        *out_nwritten = 0;
        return fail(p->error);
    }

    memcpy(p->bytes, src, p->transfer);
    *out_nwritten = p->transfer;
    return success;
}

static status_t fixture_get_size(
    void *context,
    int fd,
    off_t *out_size)
{
    assert(context != NULL);
    assert(out_size != NULL);

    struct io_fixture *p = context;
    check(fd == 12345, "size file descriptor");
    p->calls++;
    *out_size = p->file_size;
    if (p->error != 0)
        return fail(p->error);

    return success;
}

static status_t fixture_sync(void *context, int fd)
{
    assert(context != NULL);

    struct io_fixture *p = context;
    check(fd == 12345, "sync file descriptor");
    p->calls++;
    if (p->error != 0)
        return fail(p->error);

    return success;
}

static void check_io(void)
{
    struct io_fixture fixture = {0};
    const struct isam_io_ops io = {
        .context = &fixture,
        .read_at = fixture_read_at,
        .write_at = fixture_write_at,
        .get_size = fixture_get_size,
        .sync = fixture_sync
    };
    const int fd = 12345;
    const off_t offset = INT64_C(0x200000002);
    const unsigned char src[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    unsigned char dest[8] = {0};
    size_t count = 0;

    fixture.transfer = sizeof src;
    check(isam_io_write_at(&io, fd, offset, src, sizeof src, &count)
        == success, "full callback write");
    check(count == sizeof src && fixture.calls == 1, "full write count");
    check(memcmp(fixture.bytes, src, sizeof src) == 0, "written bytes");
    check(isam_io_read_at(&io, fd, offset, dest, sizeof dest, &count)
        == success, "full callback read");
    check(count == sizeof dest && fixture.calls == 2, "full read count");
    check(memcmp(dest, src, sizeof dest) == 0, "read bytes");

    fixture.transfer = 3;
    memset(fixture.bytes, 0, sizeof fixture.bytes);
    check(isam_io_write_at(&io, fd, offset, src, sizeof src, &count)
        == success, "short callback write");
    check(count == 3 && fixture.calls == 3, "short write count");
    check(memcmp(fixture.bytes, src, 3) == 0 && fixture.bytes[3] == 0,
        "short written bytes");
    memset(dest, 0, sizeof dest);
    check(isam_io_read_at(&io, fd, offset, dest, sizeof dest, &count)
        == success, "short callback read");
    check(count == 3 && fixture.calls == 4, "short read count");
    check(memcmp(dest, src, 3) == 0 && dest[3] == 0, "short read bytes");

    fixture.transfer = 0;
    check(isam_io_read_at(&io, fd, offset, dest, sizeof dest, &count)
        == success, "zero byte callback read");
    check(count == 0 && fixture.calls == 5, "zero read count");
    check(isam_io_write_at(&io, fd, offset, src, sizeof src, &count)
        == success, "zero byte callback write");
    check(count == 0 && fixture.calls == 6, "zero write count");

    fixture.error = EINTR;
    count = 123;
    status_t result = isam_io_read_at(&io, fd, offset, dest,
        sizeof dest, &count);
    check(result == failure && errno == EINTR, "read callback error");
    check(count == 123 && fixture.calls == 7, "failed read count");

    fixture.error = ENOSPC;
    result = isam_io_write_at(&io, fd, offset, src, sizeof src,
        &count);
    check(result == failure && errno == ENOSPC, "write callback error");
    check(count == 123 && fixture.calls == 8, "failed write count");

    fixture.error = 0;
    fixture.file_size = INT64_C(0x200000004);
    off_t size = 0;
    check(isam_io_get_size(&io, fd, &size) == success,
        "size callback");
    check(size == fixture.file_size && fixture.calls == 9,
        "size callback result");
    check(isam_io_sync(&io, fd) == success && fixture.calls == 10,
        "sync callback");
    fixture.error = EIO;
    fixture.file_size = 0;
    result = isam_io_get_size(&io, fd, &size);
    check(result == failure && errno == EIO, "size callback error");
    check(size == INT64_C(0x200000004) && fixture.calls == 11,
        "size unchanged on failure");
    result = isam_io_sync(&io, fd);
    check(result == failure && errno == EIO && fixture.calls == 12,
        "sync callback error");
    puts("ISAM byte I/O callback contracts: OK");
}

struct transfer_step {
    size_t count;
    int error;
};

struct transfer_fixture {
    const struct transfer_step *steps;
    size_t nsteps;
    size_t next;
    size_t done;
    unsigned char bytes[8];
};

static status_t transfer_next(struct transfer_fixture *p, int fd,
    off_t offset, size_t len, size_t *out_count)
{
    assert(p != NULL);
    assert(out_count != NULL);

    check(fd == 12345, "exact transfer descriptor");
    check(offset == 100 + (off_t)p->done, "exact transfer offset");
    check(len == sizeof p->bytes - p->done, "exact remaining length");
    check(p->next < p->nsteps, "unexpected transfer callback");
    const struct transfer_step *step = &p->steps[p->next++];
    if (step->error != 0)
        return fail(step->error);

    check(step->count <= len, "invalid fixture count");
    *out_count = step->count;
    p->done += step->count;
    return success;
}

static status_t exact_fixture_read(void *context, int fd, off_t offset,
    void *dest, size_t len, size_t *out_count)
{
    assert(context != NULL);
    assert(dest != NULL);
    assert(out_count != NULL);

    struct transfer_fixture *p = context;
    size_t start = p->done;
    if (!transfer_next(p, fd, offset, len, out_count))
        return failure;

    memcpy(dest, p->bytes + start, *out_count);
    return success;
}

static status_t exact_fixture_write(void *context, int fd, off_t offset,
    const void *src, size_t len, size_t *out_count)
{
    assert(context != NULL);
    assert(src != NULL);
    assert(out_count != NULL);

    struct transfer_fixture *p = context;
    check(memcmp(src, p->bytes + p->done, len) == 0,
        "exact write source advanced");
    return transfer_next(p, fd, offset, len, out_count);
}

static void check_exact_case(const struct transfer_step *steps,
    size_t nsteps, size_t done, int error)
{
    struct transfer_fixture fixture = {
        .steps = steps,
        .nsteps = nsteps,
        .bytes = {1, 2, 3, 4, 5, 6, 7, 8}
    };
    const struct isam_io_ops io = {
        .context = &fixture,
        .read_at = exact_fixture_read,
        .write_at = exact_fixture_write
    };
    unsigned char dest[sizeof fixture.bytes] = {0};
    status_t result = isam_io_read_exact(&io, 12345, 100, dest,
        sizeof dest);
    check(error == 0 ? result == success :
        result == failure && errno == error, "exact read result");
    check(fixture.next == nsteps && fixture.done == done,
        "exact read progress");
    check(memcmp(dest, fixture.bytes, done) == 0, "exact read bytes");
    for (size_t i = done; i < sizeof dest; i++)
        check(dest[i] == 0, "unread destination bytes");

    fixture.next = 0;
    fixture.done = 0;
    result = isam_io_write_exact(&io, 12345, 100, fixture.bytes,
        sizeof fixture.bytes);
    check(error == 0 ? result == success :
        result == failure && errno == error, "exact write result");
    check(fixture.next == nsteps && fixture.done == done,
        "exact write progress");
}

static void check_exact_io(void)
{
    const struct transfer_step full[] = {{8, 0}};
    const struct transfer_step short_io[] = {
        {0, EINTR}, {2, 0}, {0, EINTR}, {3, 0}, {3, 0}
    };
    const struct transfer_step zero[] = {{0, 0}};
    const struct transfer_step partial_zero[] = {{3, 0}, {0, 0}};
    const struct transfer_step error[] = {{3, 0}, {0, ENOSPC}};
    check_exact_case(full, sizeof full / sizeof full[0], 8, 0);
    check_exact_case(short_io, sizeof short_io / sizeof short_io[0], 8, 0);
    check_exact_case(zero, sizeof zero / sizeof zero[0], 0, EIO);
    check_exact_case(partial_zero,
        sizeof partial_zero / sizeof partial_zero[0], 3, EIO);
    check_exact_case(error, sizeof error / sizeof error[0], 3, ENOSPC);

    if (sizeof(off_t) == sizeof(int64_t)) {
        struct transfer_fixture fixture = {0};
        const struct isam_io_ops io = {
            .context = &fixture,
            .read_at = exact_fixture_read,
            .write_at = exact_fixture_write
        };
        unsigned char byte = 0;
        status_t result = isam_io_read_exact(&io, 12345, INT64_MAX,
            &byte, 1);
        check(result == failure && errno == EOVERFLOW,
            "read offset overflow");
        result = isam_io_write_exact(&io, 12345, INT64_MAX, &byte, 1);
        check(result == failure && errno == EOVERFLOW,
            "write offset overflow");
        check(fixture.next == 0, "overflow dispatched I/O");
    }

    puts("ISAM exact I/O and retry policy: OK");
}

static void check_posix_lifecycle(void)
{
    const struct isam_io_ops *p = isam_io_posix_ops();
    check(p != NULL, "POSIX backend");
    char directory[] = "./isam-io-XXXXXX";
    check(mkdtemp(directory) != NULL, "create io test directory");
    char path[sizeof directory + sizeof "/data"];
    int len = snprintf(path, sizeof path, "%s/data", directory);
    check(len > 0 && (size_t)len < sizeof path, "io test path");

    int fd = -1;
    status_t result = isam_io_open(p, path, ISAM_IO_OPEN_EXISTING, &fd);
    check(result == failure && errno == ENOENT, "open missing file");
    check(fd == -1, "file descriptor unchanged after missing open");
    check(isam_io_open(p, path, ISAM_IO_CREATE_NEW, &fd) == success,
        "create POSIX file");
    check(fd >= 0, "POSIX descriptor token");
    int flags = fcntl(fd, F_GETFD);
    check(flags >= 0 && (flags & FD_CLOEXEC) != 0, "close-on-exec");
    const unsigned char data[] = {1, 2, 3, 4};
    size_t count = 0;
    off_t size = -1;
    check(isam_io_get_size(p, fd, &size) == success && size == 0,
        "empty file size");
    unsigned char dest[sizeof data] = {0};
    check(isam_io_read_at(p, fd, 0, dest, sizeof dest, &count) == success
        && count == 0, "read empty file");
    check(isam_io_write_exact(p, fd, 0, data, sizeof data) == success,
        "seed file");
    check(isam_io_get_size(p, fd, &size) == success
        && size == (off_t)sizeof data, "file size after write");

    const off_t offset = INT64_C(0x100000011);
    const unsigned char tail[] = {5, 6, 7, 8};
    check(isam_io_write_at(p, fd, offset, tail, sizeof tail, &count)
        == success && count == sizeof tail, "large offset write");
    const off_t end = offset + (off_t)sizeof tail;
    check(isam_io_get_size(p, fd, &size) == success && size == end,
        "large file size");
    memset(dest, 0, sizeof dest);
    check(isam_io_read_at(p, fd, offset + 2, dest, sizeof dest, &count)
        == success && count == 2, "short read at end of file");
    check(memcmp(dest, tail + 2, 2) == 0 && dest[2] == 0 && dest[3] == 0,
        "short read bytes");
    check(isam_io_read_at(p, fd, end, dest, sizeof dest, &count)
        == success && count == 0, "read at end of file");
    check(lseek(fd, 0, SEEK_CUR) == 0, "positional I/O changed file offset");
    check(isam_io_sync(p, fd) == success, "sync POSIX file");

    int other = -1;
    result = isam_io_open(p, path, ISAM_IO_CREATE_NEW, &other);
    check(result == failure && errno == EEXIST, "exclusive create");
    check(other == -1, "file descriptor unchanged after duplicate create");
    check(isam_io_open(p, path, ISAM_IO_OPEN_EXISTING, &other) == success,
        "open second handle");
    check(other != fd && other >= 0, "distinct live file handles");
    check(isam_io_close(p, other) == success, "close second handle");
    check(isam_io_open(p, path, ISAM_IO_OPEN_READONLY, &other) == success,
        "open read-only descriptor");
    count = 42;
    check(!isam_io_write_at(p, other, 0, tail, sizeof tail, &count) &&
        errno == EBADF && count == 42, "write through read-only descriptor");
    check(isam_io_close(p, other) == success, "close read-only descriptor");
    other = open(path, O_WRONLY);
    check(other >= 0, "open write-only descriptor");
    check(!isam_io_read_at(p, other, 0, dest, sizeof dest, &count) &&
        errno == EBADF && count == 42, "read through write-only descriptor");
    check(isam_io_close(p, other) == success, "close write-only descriptor");
    check(isam_io_close(p, fd) == success, "close created file");
    check(fcntl(fd, F_GETFD) == -1 && errno == EBADF, "descriptor closed");

    check(isam_io_open(p, path, ISAM_IO_OPEN_EXISTING, &fd) == success,
        "reopen POSIX file");
    check(fd >= 0, "reopened descriptor token");
    check(isam_io_get_size(p, fd, &size) == success && size == end,
        "reopened file size");
    check(isam_io_read_exact(p, fd, 0, dest, sizeof dest) == success,
        "read reopened file");
    check(memcmp(dest, data, sizeof data) == 0, "reopened bytes");
    check(isam_io_read_exact(p, fd, offset, dest, sizeof dest) == success,
        "read reopened large offset");
    check(memcmp(dest, tail, sizeof tail) == 0, "reopened tail bytes");
    check(isam_io_close(p, fd) == success, "close reopened file");
    check(unlink(path) == 0, "remove io test file");
    check(!isam_io_unlink(p, path) && errno == ENOENT, "unlink missing file");
    check(rmdir(directory) == 0, "remove io test directory");
    puts("ISAM POSIX file lifecycle and positional transfers: OK");
}

static void check_bad_header(const unsigned char *src, size_t srclen,
    int expected)
{
    assert(src != NULL);
    assert(expected != 0);

    size_t record_len = 123;
    status_t result = isam_dat_header_decode(src, srclen, &record_len);
    check(result == failure && errno == expected, "invalid data header");
    check(record_len == 123, "decode changed output on failure");
}

static void check_slot_limits(void)
{
    /* A one-byte record has a two-byte stride. The state byte
     * of the last slot with a representable start is at INT64_MAX - 1. */
    const uint64_t last = (INT64_MAX - ISAM_DAT_PREFIX_LEN) / 2 + 1;
    off_t pos;
    check(isam_dat_slot_offset(last, 1, &pos) && pos == INT64_MAX - 1,
        "last representable slot offset");
    pos = -1;
    check(!isam_dat_slot_offset(last + 1, 1, &pos) &&
        errno == EOVERFLOW && pos == -1, "prefix addition overflow");
    check(!isam_dat_slot_offset(INT64_MAX / 2 + 2, 1, &pos) &&
        errno == EOVERFLOW && pos == -1, "slot multiplication overflow");

    if (SSIZE_MAX == INT64_MAX) {
        uint64_t count = 42;
        check(!isam_dat_slot_offset(1, SSIZE_MAX, &pos) &&
            errno == EOVERFLOW && pos == -1, "slot stride overflow");
        check(!isam_dat_slot_count(ISAM_DAT_PREFIX_LEN, SSIZE_MAX, &count) &&
            errno == EOVERFLOW && count == 42, "slot count stride overflow");
    }

    puts("ISAM slot stride, product and prefix boundaries: OK");
}

static void check_dat_header(void)
{
    const unsigned char expected[128] = {
        'H', 'I', 'S', 'A', 'M', 'D', 'A', 'T',
        [8] = 3, [12] = 128, [16] = 1, [24] = 4, [32] = 4
    };
    unsigned char header[sizeof expected + 1];
    memset(header, 0xff, sizeof header);
    check(ISAM_DAT_HEADER_LEN == sizeof expected, "data header length");
    check(isam_dat_header_encode(header, sizeof header, 4) == success,
        "encode data header");
    check(memcmp(header, expected, sizeof expected) == 0,
        "data header exact bytes");
    check(header[sizeof expected] == 0xff, "encode exceeded header");

    size_t record_len = 0;
    check(isam_dat_header_decode(expected, sizeof expected, &record_len)
        == success && record_len == 4, "decode data header");
    check(isam_dat_header_decode(header, sizeof header, &record_len)
        == success && record_len == 4, "decode header with trailing data");

    const size_t multi = 0x01020304;
    check(isam_dat_header_encode(header, sizeof header, multi) == success,
        "encode multibyte length");
    const unsigned char length_bytes[8] = {4, 3, 2, 1, 0, 0, 0, 0};
    check(memcmp(header + 24, length_bytes, sizeof length_bytes) == 0
        && memcmp(header + 32, length_bytes, sizeof length_bytes) == 0,
        "little-endian lengths");
    check(isam_dat_header_decode(header, sizeof header, &record_len)
        == success && record_len == multi, "decode multibyte length");

    /* Decode a 64-bit length with a nonzero upper 32-bit word. */
    if (SIZE_MAX > UINT32_MAX && SSIZE_MAX > INT32_MAX) {
        memcpy(header, expected, sizeof expected);
        header[28] = 1;
        header[36] = 1;
        check(isam_dat_header_decode(header, sizeof header, &record_len)
            == success && record_len == UINT64_C(0x100000004),
            "decode 64-bit length");
        check(isam_dat_header_encode(header, sizeof header, record_len)
            == success && header[28] == 1 && header[36] == 1,
            "encode 64-bit length");
    }

    for (size_t i = 0; i < sizeof expected; i++)
        check_bad_header(expected, i, EIO);

    const struct {
        size_t offset;
        unsigned char value;
        int error;
    } bad[] = {
        {0, 'X', EINVAL},
        {8, 1, ENOTSUP}, {8, 2, ENOTSUP}, {8, 4, ENOTSUP},
        {12, 127, EIO},
        {16, 2, ENOTSUP},
        {20, 1, EIO},
        {32, 5, EIO},
        {40, 1, EIO}, {48, 1, EIO}, {56, 1, EIO},
        {127, 1, EIO}
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        memcpy(header, expected, sizeof expected);
        header[bad[i].offset] = bad[i].value;
        check_bad_header(header, sizeof expected, bad[i].error);
    }

    memcpy(header, expected, sizeof expected);
    memset(header + 24, 0, 16);
    check_bad_header(header, sizeof expected, EIO);
    memset(header + 24, 0xff, 16);
    check_bad_header(header, sizeof expected, EOVERFLOW);

    memcpy(header, expected, sizeof expected);
    status_t result = isam_dat_header_encode(header, sizeof header,
        (size_t)SSIZE_MAX);
    check(result == failure && errno == EOVERFLOW, "encode length overflow");
    check(memcmp(header, expected, sizeof expected) == 0,
        "encode modified destination on failure");
    puts("ISAM data header codec and validation: OK");
}

static void check_bad_idx_header(const unsigned char *src, size_t srclen,
    int expected)
{
    assert(src != NULL);
    assert(expected != 0);

    struct isam_idx_header header = {123, {99}};
    status_t result = isam_idx_header_decode(src, srclen, &header);
    check(result == failure && errno == expected, "invalid index dictionary");
    check(header.record_len == 123 && header.roots[0] == 99,
        "index decode changed output on failure");
}

static void check_idx_header(void)
{
    const unsigned char expected[4096] = {
        'H', 'I', 'S', 'A', 'M', 'I', 'D', 'X',
        [8] = 3, [13] = 0x10, [16] = 4
    };
    unsigned char bytes[sizeof expected + 2];
    unsigned char *buf = bytes + 1;
    memset(bytes, 0xff, sizeof bytes);
    check(ISAM_IDX_PAGE_SIZE == sizeof expected, "index dictionary page size");

    struct isam_idx_header header = { .record_len = 4 };
    check(isam_idx_header_encode(buf, sizeof expected + 1, &header)
        == success, "encode empty index dictionary");
    check(memcmp(buf, expected, sizeof expected) == 0,
        "index dictionary exact bytes");
    check(bytes[0] == 0xff && buf[sizeof expected] == 0xff,
        "index encode exceeded page");

    struct isam_idx_header decoded = {123, {99}};
    check(isam_idx_header_decode(buf, sizeof expected + 1, &decoded)
        == success && decoded.record_len == 4 &&
        !decoded.roots[0] && !decoded.roots[63],
        "decode empty dictionary with trailing data");

    const unsigned char populated[4096] = {
        'H', 'I', 'S', 'A', 'M', 'I', 'D', 'X',
        [8] = 3, [13] = 0x10, [16] = 4, 3, 2, 1,
        [40] = 7, 6, 5, 4, 3, 2, [544] = 9
    };
    header.record_len = 0x01020304;
    header.roots[0] = UINT64_C(0x020304050607);
    header.roots[63] = 9;
    check(isam_idx_header_encode(buf, sizeof expected, &header) == success,
        "encode populated dictionary");
    check(memcmp(buf, populated, sizeof populated) == 0,
        "index dictionary multibyte exact bytes");
    check(isam_idx_header_decode(populated, sizeof populated, &decoded)
        == success && decoded.record_len == header.record_len &&
        !memcmp(decoded.roots, header.roots, sizeof header.roots),
        "decode populated dictionary");

    if (SIZE_MAX > UINT32_MAX && SSIZE_MAX > INT32_MAX) {
        memcpy(buf, expected, sizeof expected);
        buf[20] = 1;
        check(isam_idx_header_decode(buf, sizeof expected, &decoded)
            == success && decoded.record_len == UINT64_C(0x100000004),
            "decode 64-bit index record length");
        check(isam_idx_header_encode(buf, sizeof expected, &decoded)
            == success && buf[20] == 1, "encode 64-bit index record length");
    }

    for (size_t i = 0; i < sizeof expected; i++)
        check_bad_idx_header(expected, i, EIO);

    const struct {
        size_t offset;
        unsigned char value;
        int error;
    } bad[] = {
        {0, 'X', EINVAL}, {8, 1, ENOTSUP}, {8, 2, ENOTSUP},
        {24, 1, EIO}, {39, 1, EIO}, {13, 8, EIO},
        {16, 0, EIO}, {552, 1, EIO}, {4095, 1, EIO}
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        memcpy(buf, expected, sizeof expected);
        buf[bad[i].offset] = bad[i].value;
        check_bad_idx_header(buf, sizeof expected, bad[i].error);
    }

    memcpy(buf, expected, sizeof expected);
    memset(buf + 16, 0xff, 8);
    check_bad_idx_header(buf, sizeof expected, EOVERFLOW);
    memcpy(buf, expected, sizeof expected);
    buf[40] = buf[544] = 3;
    check_bad_idx_header(buf, sizeof expected, EIO);
    buf[40] = 0;
    for (unsigned char page = 1; page <= 2; page++) {
        buf[544] = page;
        check_bad_idx_header(buf, sizeof expected, EIO);
    }

    memset(buf + 544, 0xff, 8);
    check_bad_idx_header(buf, sizeof expected, EOVERFLOW);

    memcpy(buf, expected, sizeof expected);
    header.record_len = (size_t)SSIZE_MAX;
    status_t result = isam_idx_header_encode(buf, sizeof expected, &header);
    check(result == failure && errno == EOVERFLOW,
        "index encode length overflow");
    check(memcmp(buf, expected, sizeof expected) == 0,
        "index encode changed destination on length failure");

    header.record_len = 4;
    header.roots[0] = UINT64_MAX;
    result = isam_idx_header_encode(buf, sizeof expected, &header);
    check(result == failure && errno == EOVERFLOW,
        "index encode page offset overflow");
    check(memcmp(buf, expected, sizeof expected) == 0,
        "index encode changed destination on page failure");

    /* The page start fits off_t, but its exclusive end does not. */
    const uint64_t partial = INT64_MAX / ISAM_IDX_PAGE_SIZE;
    header = (struct isam_idx_header){
        .record_len = 4, .roots = {partial}
    };
    check(!isam_idx_header_encode(buf, sizeof expected, &header) &&
        errno == EOVERFLOW && !memcmp(buf, expected, sizeof expected),
        "reject partial final page without changing dictionary");
    header.roots[0] = header.roots[63] = 3;
    check(!isam_idx_header_encode(buf, sizeof expected, &header) &&
        errno == EIO && !memcmp(buf, expected, sizeof expected),
        "reject shared root without changing dictionary");
    header.roots[63] = partial - 1;
    check(isam_idx_header_encode(buf, sizeof expected, &header) &&
        isam_idx_header_decode(buf, sizeof expected, &decoded) &&
        decoded.roots[63] == partial - 1, "last complete index page");
    puts("ISAM index dictionary codec and validation: OK");
}

static status_t fail_header_write(void *context, int fd, off_t offset,
    const void *src, size_t srclen, size_t *out_nwritten)
{
    assert(fd >= 0 && offset >= 0);
    assert(src != NULL && srclen > 0 && out_nwritten != NULL);

    (void)context;
    (void)fd;
    (void)offset;
    (void)src;
    (void)srclen;
    (void)out_nwritten;
    return fail(ENOSPC);
}

static status_t fail_header_read(void *context, int fd, off_t offset,
    void *dest, size_t destsize, size_t *out_nread)
{
    assert(fd >= 0 && offset >= 0);
    assert(dest != NULL && destsize > 0 && out_nread != NULL);

    (void)context;
    (void)fd;
    (void)offset;
    (void)dest;
    (void)destsize;
    (void)out_nread;
    return fail(EIO);
}

static status_t fail_file_close(void *context, int fd)
{
    assert(fd >= 0);

    (void)context;
    if (!isam_io_close(isam_io_posix_ops(), fd))
        return failure;

    return fail(EIO);
}

static status_t fail_file_unlink(void *context, const char *path)
{
    assert(path != NULL);
    assert(*path != '\0');

    (void)context;
    (void)path;
    return fail(EACCES);
}

static void check_bad_idx_open(const struct isam_io_ops *ops,
    const char *path, int expected)
{
    assert(ops != NULL && path != NULL && *path != '\0');
    assert(expected != 0);

    int fd = -1;
    struct isam_idx_header header = {123, {99}};
    uint64_t npages = 321;
    status_t result = isam_idx_open(ops, path, ISAM_IO_OPEN_READONLY,
        &fd, &header, &npages);
    check(result == failure && errno == expected, "invalid index open");
    check(fd == -1 && npages == 321 && header.record_len == 123 &&
        header.roots[0] == 99,
        "failed index open changed outputs");
}

static status_t fail_idx_size(void *context, int fd, off_t *out_size)
{
    assert(fd >= 0 && out_size != NULL);

    (void)context;
    (void)fd;
    (void)out_size;
    return fail(EACCES);
}

static status_t track_failed_close(void *context, int fd)
{
    assert(context != NULL);
    assert(fd >= 0);

    size_t *closed = context;
    (*closed)++;
    return fail_file_close(NULL, fd);
}

/* Both file_close and the paired checker close .idx before .dat.
 * Consume each descriptor even when reporting a delayed error. */
static status_t fail_second_close(void *context, int fd)
{
    assert(context != NULL && fd >= 0);

    size_t *closed = context;
    check(*closed < 2, "unexpected close retry");
    check(isam_io_close(isam_io_posix_ops(), fd) == success, "consume descriptor");
    (*closed)++;
    return *closed == 2 ? fail(ENOSPC) : success;
}

static void check_idx_lifecycle(void)
{
    char directory[] = "/tmp/isam-idx-XXXXXX";
    check(mkdtemp(directory) != NULL, "create index test directory");
    char path[sizeof directory + sizeof "/data.idx"];
    int len = snprintf(path, sizeof path, "%s/data.idx", directory);
    check(len > 0 && (size_t)len < sizeof path, "index test path");

    const struct isam_io_ops *ops = isam_io_posix_ops();
    check_bad_idx_open(ops, path, ENOENT);
    check(isam_idx_create(ops, path, 4) == success, "create index file");
    status_t result = isam_idx_create(ops, path, 8);
    check(result == failure && errno == EEXIST, "exclusive index create");

    int fd;
    struct isam_idx_header header;
    uint64_t npages;
    check(isam_idx_open(ops, path, ISAM_IO_OPEN_READONLY,
        &fd, &header, &npages) == success, "open index read-only");
    check((fcntl(fd, F_GETFL) & O_ACCMODE) == O_RDONLY,
        "index opened read-only");
    check(header.record_len == 4 && npages == 3, "empty index metadata");
    const unsigned char expected[3 * 4096] = {
        'H', 'I', 'S', 'A', 'M', 'I', 'D', 'X',
        [8] = 3, [13] = 0x10, [16] = 4, [4096] = 3, [8192] = 1
    };
    unsigned char bytes[sizeof expected];
    check(isam_io_read_exact(ops, fd, 0, bytes, sizeof bytes) == success &&
        memcmp(bytes, expected, sizeof bytes) == 0, "index file bytes");
    check(isam_io_close(ops, fd) == success, "close read-only index");

    check(isam_idx_open(ops, path, ISAM_IO_OPEN_EXISTING,
        &fd, &header, &npages) == success, "open index read/write");
    check((fcntl(fd, F_GETFL) & O_ACCMODE) == O_RDWR,
        "index opened read/write");
    bytes[40] = 3;
    check(isam_io_write_exact(ops, fd, 0, bytes, sizeof bytes) == success,
        "write root past EOF");
    check_bad_idx_open(ops, path, EIO);
    bytes[40] = 0;
    check(isam_io_write_exact(ops, fd, 0, bytes, sizeof bytes) == success,
        "restore empty roots");
    check(ftruncate(fd, 2 * ISAM_IDX_PAGE_SIZE) == 0, "truncate page top");
    check_bad_idx_open(ops, path, EIO);
    header = (struct isam_idx_header){123, {99}};
    npages = 321;
    result = isam_idx_read_metadata(ops, fd, &header, &npages);
    check(result == failure && errno == EIO && npages == 321 &&
        header.record_len == 123 && header.roots[0] == 99, "metadata outputs on failure");

    check(isam_io_write_exact(ops, fd, 0, expected, sizeof expected) == success,
        "restore dictionary fixture");
    check(ftruncate(fd, ISAM_IDX_PAGE_SIZE + 1) == 0, "partial index page");
    check_bad_idx_open(ops, path, EIO);
    check(ftruncate(fd, ISAM_IDX_PAGE_SIZE - 1) == 0, "short dictionary");
    check_bad_idx_open(ops, path, EIO);
    check(isam_io_write_exact(ops, fd, 0, expected, sizeof expected) == success,
        "restore full dictionary");
    bytes[0] = 'X';
    check(isam_io_write_exact(ops, fd, 0, bytes, sizeof bytes) == success,
        "damage dictionary magic");
    check_bad_idx_open(ops, path, EINVAL);
    check(isam_io_write_exact(ops, fd, 0, expected, sizeof expected) == success,
        "restore dictionary magic");
    check(isam_io_close(ops, fd) == success, "close modified index");

    struct isam_io_ops injected = *ops;
    injected.read_at = fail_header_read;
    check_bad_idx_open(&injected, path, EIO);
    injected = *ops;
    injected.get_size = fail_idx_size;
    size_t closed = 0;
    injected.context = &closed;
    injected.close = track_failed_close;
    check_bad_idx_open(&injected, path, EACCES);
    check(closed == 1, "failed index open consumed descriptor once");
    check(isam_io_unlink(ops, path) == success, "remove index fixture");

    result = isam_idx_create(ops, path, (size_t)SSIZE_MAX);
    check(result == failure && errno == EOVERFLOW, "invalid index length");
    check_bad_idx_open(ops, path, ENOENT);

    injected = *ops;
    injected.write_at = fail_header_write;
    injected.close = fail_file_close;
    result = isam_idx_create(&injected, path, 4);
    check(result == failure && errno == ENOSPC, "preserve index write error");
    check_bad_idx_open(ops, path, ENOENT);
    injected = *ops;
    injected.close = fail_file_close;
    result = isam_idx_create(&injected, path, 4);
    check(result == failure && errno == EIO, "index create close error");
    check_bad_idx_open(ops, path, ENOENT);
    injected.write_at = fail_header_write;
    injected.unlink = fail_file_unlink;
    result = isam_idx_create(&injected, path, 4);
    check(result == failure && errno == ENOSPC, "index cleanup error");
    check(isam_io_unlink(ops, path) == success, "remove failed index creation");

    check(rmdir(directory) == 0, "remove index test directory");
    puts("ISAM index file lifecycle and metadata I/O: OK");
}

static void remove_index(const char *directory)
{
    assert(directory != NULL);

    char path[256];
    int len = snprintf(path, sizeof path, "%s/data.idx", directory);
    check(len > 0 && (size_t)len < sizeof path, "index cleanup path");
    check(unlink(path) == 0, "remove paired index");
}

static void check_bitset(void)
{
    const uint64_t sizes[] = {0, 1, 7, 8, 9, 63, 64, 65, 510, 511, 4097};
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        uint64_t n = sizes[i];
        struct isam_bitset *p = isam_bitset_new(n);
        check(p != NULL, "allocate checker bitset");
        check(!isam_bitset_mark(p, 0) && errno == EIO, "bitset ID zero");
        check(!isam_bitset_mark(p, n + 1) && errno == EIO, "bitset past end");
        check(!isam_bitset_mark(p, UINT64_MAX) && errno == EIO, "bitset max ID");
        for (uint64_t id = 1; id <= n; id++) {
            check(!isam_bitset_has(p, id), "bit initially clear");
            if (id % 2 != 0)
                check(isam_bitset_mark(p, id) == success, "mark odd bit");
        }

        for (uint64_t id = n; id > 0; id--) {
            check(isam_bitset_has(p, id) == (id % 2 != 0), "bit isolation");
            if (id % 2 == 0)
                check(isam_bitset_mark(p, id) == success, "mark even bit");

            check(!isam_bitset_mark(p, id) && errno == EIO, "duplicate bit");
            check(isam_bitset_has(p, id), "duplicate preserved bit");
        }

        isam_bitset_free(p);
    }

    puts("ISAM checker bitset boundaries and duplicate detection: OK");
}

static void check_list_damage(const char *base, const char *path,
    off_t offset, unsigned char value, uint64_t page, uint64_t record)
{
    assert(base != NULL && path != NULL && offset >= 0);

    int fd = open(path, O_RDWR);
    check(fd >= 0, "open list damage fixture");
    unsigned char saved;
    check(pread(fd, &saved, 1, offset) == 1 && saved != value,
        "save original list byte");
    check(pwrite(fd, &value, 1, offset) == 1, "damage list byte");
    struct isam_check_error e;
    status_t result = isam_check_pair(isam_io_posix_ops(), base, &e);
    if (result || errno != EIO || e.page != page || e.record != record) {
        fprintf(stderr, "%s offset %jd: expected page %ju record %ju\n",
            path, (intmax_t)offset, (uintmax_t)page, (uintmax_t)record);
        exit(EXIT_FAILURE);
    }

    unsigned char actual;
    check(pread(fd, &actual, 1, offset) == 1 && actual == value,
        "checker modified damaged byte");
    check(pwrite(fd, &saved, 1, offset) == 1 && close(fd) == 0,
        "restore damaged fixture");
}

/* The candidate is detached. Damage one reference to claim it, then
 * require rejection before the first write. */
static void check_release_claims(int fd)
{
    assert(fd >= 0);

    const uint64_t candidate = 1027;
    const struct isam_io_ops *ops = isam_io_posix_ops();
    struct isam_io_ops guarded = *ops;
    guarded.write_at = fail_header_write;
    const off_t head = 2 * ISAM_IDX_PAGE_SIZE;
    const off_t claims[] = {
        24, 32, 40,     /* Reserved fields and first root. */
        head + 8, head + 16  /* Successor and first listed page. */
    };
    unsigned char id[8], saved[8];
    isam_encode_uint(id, sizeof id, candidate);
    for (size_t i = 0; i < sizeof claims / sizeof claims[0]; i++) {
        off_t pos = claims[i];
        check(isam_io_read_exact(ops, fd, pos, saved, sizeof saved) &&
            memcmp(id, saved, sizeof id) != 0, "save ownership field");
        check(isam_io_write_exact(ops, fd, pos, id, sizeof id) == success,
            "claim detached page");
        check(!isam_idx_page_release(&guarded, fd, candidate) && errno == EIO,
            "reject conflicting owner before write");
        check(isam_io_write_exact(ops, fd, pos, saved, sizeof saved) == success,
            "restore ownership field");
    }
}

static void check_list_links(const char *base, int fd)
{
    assert(base != NULL && *base && fd >= 0);

    /* Page chain 2 -> 1024 -> 513, record chain 1 -> 1029 -> 1028.
     * The page top lists 1025 through 1027. */
    const char *list = "invalid free-list page or link";
    const char *records = "invalid record-list page or link";
    const char *marker = "invalid free page marker, slot or link";
    const struct {
        off_t page;
        off_t field;
        uint64_t value;
        uint64_t reported;
        const char *reason;
    } cases[] = {
        {513, 8, 1024, 3, marker},
        {1028, 8, 1029, 1029, "repeated record-list page"},
        {1024, 8, 2, 1024, list},
        {2, 8, 1, 2, list},
        {1, 8, 2, 1, records},
        {1024, 16, 0, 1024, list},
        {1024, 16, 1030, 1024, list},
        {1024, 16, 1024, 1024, list},
        {1024, 16, 2, 1024, list},
        {1024, 16, 513, 1024, list},
        {1024, 16, 1, 1024, list},
        {2, 24, 1025, 1025, "duplicate free page"},
        {1025, 0, 0, 1025, marker},
        {1025, 8, 513, 1025, marker},
        {1025, ISAM_IDX_PAGE_SIZE - 8, 1, 1025, marker}
    };

    const struct isam_io_ops *ops = isam_io_posix_ops();
    struct isam_check_error e;
    check(isam_check_pair(ops, base, &e) == success, "valid allocation lists");
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        off_t pos = cases[i].page * ISAM_IDX_PAGE_SIZE + cases[i].field;
        unsigned char saved[8], damage[8], actual[8];
        isam_encode_uint(damage, sizeof damage, cases[i].value);
        check(isam_io_read_exact(ops, fd, pos, saved, sizeof saved) &&
            memcmp(saved, damage, sizeof saved) != 0, "save list field");
        check(isam_io_write_exact(ops, fd, pos, damage, sizeof damage) == success,
            "damage list field");
        if (isam_check_pair(ops, base, &e) || errno != EIO ||
            strcmp(e.suffix, ".idx") || e.page != cases[i].reported ||
            e.record || strcmp(e.reason, cases[i].reason)) {
            fprintf(stderr, "List case %zu: %s page %ju: %s\n",
                i, e.suffix, (uintmax_t)e.page, e.reason);
            exit(EXIT_FAILURE);
        }

        check(isam_io_read_exact(ops, fd, pos, actual, sizeof actual) &&
            !memcmp(actual, damage, sizeof actual), "checker changed list field");
        check(isam_io_write_exact(ops, fd, pos, saved, sizeof saved) == success,
            "restore list field");
    }

    check(isam_check_pair(ops, base, &e) == success, "restored allocation lists");
}

static void check_page_cycle(void)
{
    char dir[] = "./isam-cycle-XXXXXX";
    check(mkdtemp(dir) != NULL, "create cycle directory");
    char base[sizeof dir + sizeof "/data"];
    char idx[sizeof dir + sizeof "/data.idx"];
    char dat[sizeof dir + sizeof "/data.dat"];
    check(snprintf(base, sizeof base, "%s/data", dir) > 0, "cycle base");
    check(snprintf(idx, sizeof idx, "%s.idx", base) > 0, "cycle index");
    check(snprintf(dat, sizeof dat, "%s.dat", base) > 0, "cycle data");

    struct isam_env *env = isam_env_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    check(env && schema && isam_env_bind(env, dir), "cycle environment");
    check(build_and_close(env, "data", schema) == success, "create cycle pair");
    check(isam_env_unbind(env) == success, "close cycle environment");
    isam_env_free(env);
    isam_schema_free(schema);

    const struct isam_io_ops *ops = isam_io_posix_ops();
    int fd;
    check(isam_io_open(ops, idx, ISAM_IO_OPEN_EXISTING, &fd) == success,
        "open cycle fixture");
    for (uint64_t i = 3; i <= 1027; i++) {
        uint64_t id;
        check(isam_idx_page_alloc(ops, fd, &id) && id == i, "seed cycle pages");
    }

    /* A deleted four-byte record occupies five zero bytes. Build
     * three record-list pages before releasing any index pages. */
    check(truncate(dat, ISAM_DAT_PREFIX_LEN + 1021 * 5) == 0,
        "seed deleted slots");
    for (uint64_t i = 1; i <= 1021; i++)
        check(isam_idx_record_push(ops, fd, 1021, i) == success,
            "build record chain");

    for (uint64_t i = 3; i <= 1024; i++)
        check(isam_idx_page_release(ops, fd, i) == success, "build page chain");

    /* The skipped group is locally valid, but now unreachable. */
    struct isam_check_error error;
    const unsigned char skip[] = {1, 2}, original[] = {0, 4};
    off_t link = 2 * 4096 + 8;
    check(isam_io_write_exact(ops, fd, link, skip, 2) &&
        !isam_check_pair(ops, base, &error) && errno == EIO &&
        error.page == 514 && !strcmp(error.reason, "unreferenced index page"),
        "detect group skipped by empty top");
    check(isam_io_write_exact(ops, fd, link, original, 2) == success, "restore group");
    check(isam_idx_page_release(ops, fd, 1025) &&
        isam_idx_page_release(ops, fd, 1026), "populate permanent top");
    check_release_claims(fd);
    check(isam_idx_page_release(ops, fd, 1027) == success, "release after restore");
    check_list_links(base, fd);

    check(isam_io_close(ops, fd) == success, "close cycle fixture");
    check(unlink(dat) == 0 && unlink(idx) == 0 && rmdir(dir) == 0,
        "remove cycle pair");
    puts("ISAM free-list cycles, links, markers and page ownership: OK");
}

static void check_pair_io(const char *base);

static void check_pair_reuse(void)
{
    char dir[] = "./isam-pair-XXXXXX";
    check(mkdtemp(dir) != NULL, "create pair directory");
    char dat[sizeof dir + sizeof "/data.dat"];
    char idx[sizeof dir + sizeof "/data.idx"];
    check(snprintf(dat, sizeof dat, "%s/data.dat", dir) > 0, "pair data path");
    check(snprintf(idx, sizeof idx, "%s/data.idx", dir) > 0, "pair index path");
    char base[sizeof dir + sizeof "/data"];
    check(snprintf(base, sizeof base, "%s/data", dir) > 0, "pair base");
    struct isam_check_error e;
    struct isam_env *env = isam_env_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    struct isam_file *p = isam_file_new();
    check(env && schema && p && isam_env_bind(env, dir), "pair setup");
    const struct isam_io_ops *ops = isam_io_posix_ops();
    check(isam_idx_create(ops, idx, 8) == success, "seed lone index");
    check(!isam_file_bind(p, env, "data") && errno == ENOENT,
        "lone index cannot open");
    check(!isam_file_build(env, "data", schema) && errno == EEXIST,
        "exclusive creation with existing index");
    check(access(dat, F_OK) == -1 && errno == ENOENT, "rollback data create");
    check(unlink(idx) == 0, "existing index survived");
    check(build_and_close(env, "data", schema) == success, "create pair");
    check(unlink(idx) == 0, "remove index to test orphan");
    check(!isam_file_bind(p, env, "data") && errno == ENOENT,
        "lone data cannot open");
    check(!isam_file_build(env, "data", schema) && errno == EEXIST,
        "lone data cannot be replaced");
    check(isam_idx_create(ops, idx, 8) == success, "replace with wrong index");
    check(!isam_file_bind(p, env, "data") && errno == EIO,
        "reject mismatched record lengths");
    check(!isam_check_pair(ops, base, &e) && errno == EIO, "check unequal lengths");
    check(unlink(idx) == 0 && isam_idx_create(ops, idx, 4) &&
        isam_file_bind(p, env, "data"), "reuse handle after failed opens");
    check(isam_check_pair(ops, base, &e) == success, "check empty pair");

    uint64_t id;
    for (uint32_t i = 1; i <= 1024; i++)
        check(isam_record_insert(p, &i, &id) && id == i,
            "seed paired slots");

    for (uint32_t i = 2; i <= 1024; i += 2)
        check(isam_record_delete(p, i) == success, "delete even slots");

    check(isam_check_pair(ops, base, &e) == success, "check chained records");
    check_pair_io(base);
    /* Page 1 holds 1022 and 1024. Page 3 holds the full group. */
    check_list_damage(base, idx, 4096 + 24, 254, 1, 0);
    check_list_damage(base, idx, 12288 + 16 + 509 * 8, 254, 3, 1022);
    check_list_damage(base, idx, 4096 + 8, 2, 1, 0);
    check_list_damage(base, idx, 4096 + 8, 0, 3, 0);

    check(isam_file_unbind(p) && isam_file_bind(p, env, "data"),
        "reopen across record stack boundary");
    for (uint32_t i = 1024; i > 0; i -= 2) {
        uint32_t value = i + 2000;
        check(isam_record_insert(p, &value, &id) && id == i,
            "reuse even slots in reverse order");
    }

    struct stat st;
    check(stat(dat, &st) == 0 && st.st_size == 32768 + 1024 * 5,
        "no growth during reuse");
    check(isam_check_pair(ops, base, &e) == success, "check reclaimed pages");
    check_list_damage(base, idx, 4096 + 8, 3, 1, 0);
    check_list_damage(base, idx, 4096 + 4, 1, 1, 0);
    check_list_damage(base, idx, 8192 + 8, 2, 2, 0);
    check_list_damage(base, idx, 12288 + 4, 1, 3, 0);
    uint32_t value;
    for (uint32_t i = 1; i <= 1024; i++) {
        check(isam_record_get(p, i, &value) &&
            value == (i % 2 ? i : i + 2000),
            "verify every neighbor and replacement");
    }

    check(isam_record_insert(p, &value, &id) && id == 1025,
        "append when stack exhausted");
    check(isam_file_unbind(p) == success, "close before damage");
    int fd;
    check(isam_io_open(ops, idx, ISAM_IO_OPEN_EXISTING, &fd) &&
        isam_idx_record_push(ops, fd, 1025, 1) && isam_io_close(ops, fd),
        "point free list at live slot");
    check(!isam_check_pair(ops, base, &e) && errno == EIO && e.record == 1,
        "checker rejects live record on free list");
    check(isam_file_bind(p, env, "data") == success, "open damaged pair");
    id = 999;
    for (size_t i = 0; i < 2; i++)
        check(!isam_record_insert(p, &value, &id) &&
            errno == EIO && id == 999, "reject live candidate without pop");

    check(isam_record_get(p, 1, &value) && value == 1,
        "live slot untouched");
    check(isam_file_unbind(p) && isam_env_unbind(env), "close damaged pair");
    isam_file_free(p);
    isam_schema_free(schema);
    isam_env_free(env);
    check(unlink(dat) == 0 && unlink(idx) == 0 && rmdir(dir) == 0,
        "remove pair fixture");
    puts("ISAM paired files, multi-page reuse and live slot protection: OK");
}

static void check_file_paths(void)
{
    char directory[] = "./isam-path-XXXXXX";
    check(mkdtemp(directory) != NULL, "create path test directory");

    char envpath[sizeof directory + sizeof "/"];
    int len = snprintf(envpath, sizeof envpath, "%s/", directory);
    check(len > 0 && (size_t)len < sizeof envpath, "environment path");

    char subdir[sizeof directory + sizeof "/sub"];
    len = snprintf(subdir, sizeof subdir, "%s/sub", directory);
    check(len > 0 && (size_t)len < sizeof subdir, "subdirectory path");
    check(mkdir(subdir, 0700) == 0, "create subdirectory");

    char path[sizeof subdir + sizeof "/data.dat"];
    len = snprintf(path, sizeof path, "%s/data.dat", subdir);
    check(len > 0 && (size_t)len < sizeof path, "nested file path");

    struct isam_env *env = isam_env_new();
    struct isam_file *p = isam_file_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    check(env != NULL && p != NULL && schema != NULL, "allocate path objects");
    check(isam_env_bind(env, envpath) == success, "open env with trailing slash");

    check(build_and_close(env, "sub//data", schema) == success,
        "create nested data file with repeated separators");
    struct stat st;
    check(stat(path, &st) == 0 && S_ISREG(st.st_mode) && st.st_size == 32768,
        "nested data file exists at expected path");
    status_t result = build_and_close(env, "sub/data", schema);
    check(result == failure && errno == EEXIST, "duplicate nested data file");
    check(isam_file_bind(p, env, "sub/./data") == success,
        "open nested data file");
    check(isam_file_unbind(p) == success, "close nested data file");
    check(isam_file_bind(p, env, "sub/../sub/data") == success,
        "resolve dot-dot component");
    check(isam_file_unbind(p) == success, "close resolved data file");
    check(isam_file_bind(p, env, "/sub/data") == success,
        "leading slash does not override environment");
    check(isam_file_unbind(p) == success, "close prefixed data file");

    result = build_and_close(env, "missing/data", schema);
    check(result == failure && errno == ENOENT, "missing parent on create");
    result = isam_file_bind(p, env, "missing/data");
    check(result == failure && errno == ENOENT, "missing parent on open");

    isam_file_free(p);
    check(isam_env_unbind(env) == success, "close path env");
    isam_env_free(env);
    isam_schema_free(schema);
    check(unlink(path) == 0, "remove nested data file");
    remove_index(subdir);
    check(rmdir(subdir) == 0, "remove subdirectory");
    check(rmdir(directory) == 0, "remove path test directory");
    puts("ISAM nested paths and repeated separators: OK");
}

static void check_file_lifecycle(void)
{
    char directory[] = "./isam-dat-XXXXXX";
    check(mkdtemp(directory) != NULL, "create data test directory");
    char path[sizeof directory + sizeof "/data.dat"];
    int len = snprintf(path, sizeof path, "%s/data.dat", directory);
    check(len > 0 && (size_t)len < sizeof path, "data test path");
    const struct isam_io_ops *ops = isam_io_posix_ops();
    struct isam_env *env = isam_env_new();
    struct isam_file *p = isam_file_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    struct isam_schema *varlen = isam_schema_new(4, 8);
    check(env != NULL && p != NULL && schema != NULL && varlen != NULL,
        "allocate data file objects");
    check(isam_env_bind(env, directory) == success, "open data env");
    status_t result = isam_file_bind(p, env, "data");
    check(result == failure && errno == ENOENT, "open missing data file");
    result = build_and_close(env, "data", varlen);
    check(result == failure && errno == ENOTSUP, "reject varlen create");

    struct isam_schema *empty = isam_schema_new(0, 0);
    struct isam_schema *huge = isam_schema_new(SSIZE_MAX, SSIZE_MAX);
    check(empty && huge, "allocate boundary schemas");
    check(!isam_file_build(env, "data", empty) && errno == ENOTSUP,
        "reject zero-length records");
    check(!isam_file_build(env, "data", huge) && errno == EOVERFLOW,
        "reject oversized slot");
    isam_schema_free(empty);
    isam_schema_free(huge);
    check(build_and_close(env, "data", schema) == success,
        "create ISAM data file");

    static const unsigned char expected[32768] = {
        'H', 'I', 'S', 'A', 'M', 'D', 'A', 'T',
        [8] = 3, [12] = 128, [16] = 1, [24] = 4, [32] = 4
    };
    int fd = -1;
    check(isam_io_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd) == success,
        "open raw data file");
    off_t size;
    unsigned char header[sizeof expected];
    check(isam_io_get_size(ops, fd, &size) == success && size == 32768,
        "empty data file size");
    check(isam_io_read_exact(ops, fd, 0, header, sizeof header) == success,
        "read persisted metadata");
    check(memcmp(header, expected, sizeof expected) == 0,
        "persisted header bytes");
    check(isam_io_close(ops, fd) == success, "close raw data file");
    result = build_and_close(env, "data", schema);
    check(result == failure && errno == EEXIST, "duplicate data create");
    check(isam_file_bind(p, env, "data") == success, "open data file");
    check(isam_file_unbind(p) == success, "close data file");
    uint32_t id;
    check(isam_schema_add_index(schema, ISAM_INDEX_UNIQUE, &id) == success,
        "add incomplete index");
    result = build_and_close(env, "indexed", schema);
    check(result == failure && errno == EINVAL, "reject incomplete secondary create");
    result = isam_file_bind(p, env, "indexed");
    check(result == failure && errno == ENOENT, "no indexed file created");
    isam_schema_free(schema);
    schema = isam_schema_new(4, 4);
    check(schema != NULL, "allocate primary schema");
    check(isam_schema_add_primary(schema, ISAM_INDEX_UNIQUE) == success,
        "add incomplete primary");
    /* Exercise the writer directly. File creation rejects this
     * definition before it opens either component. */
    FILE *tmp = tmpfile();
    check(tmp != NULL, "create definition fixture");
    check(!isam_dat_write_definitions(ops, fileno(tmp), schema) &&
        errno == EINVAL, "reject incomplete definition in writer");
    check(isam_io_get_size(ops, fileno(tmp), &size) && !size &&
        fclose(tmp) == 0, "incomplete definition wrote no bytes");
    result = build_and_close(env, "indexed", schema);
    check(result == failure && errno == EINVAL, "reject incomplete primary create");
    result = isam_file_bind(p, env, "indexed");
    check(result == failure && errno == ENOENT, "no primary file created");
    isam_schema_free(schema);
    schema = isam_schema_new(4, 4);
    check(schema != NULL, "allocate replacement schema");
    check(isam_env_unbind(env) == success, "close data env");

    struct isam_io_ops injected = *ops;
    injected.write_at = fail_header_write;
    isam_env_set_io_ops(env, &injected);
    check(isam_env_bind(env, directory) == success, "open failing env");
    result = build_and_close(env, "failed", schema);
    check(result == failure && errno == ENOSPC, "header write failure");
    result = isam_file_bind(p, env, "failed");
    check(result == failure && errno == ENOENT, "failed create cleaned up");
    size_t closed = 0;
    injected.context = &closed;
    injected.close = track_failed_close;
    check(!isam_file_build(env, "failed", schema) && errno == ENOSPC &&
        closed == 1, "write error survives failed close");
    injected.close = ops->close;
    check(isam_env_unbind(env) == success, "close failing env");

    injected.unlink = fail_file_unlink;
    check(isam_env_bind(env, directory) == success, "open cleanup failing env");
    result = build_and_close(env, "failed", schema);
    check(result == failure && errno == ENOSPC, "preserve create error");
    check(isam_env_unbind(env) == success, "close cleanup failing env");
    char failed_path[sizeof directory + sizeof "/failed.dat"];
    len = snprintf(failed_path, sizeof failed_path, "%s/failed.dat", directory);
    check(len > 0 && (size_t)len < sizeof failed_path, "failed data path");
    check(isam_io_unlink(ops, failed_path) == success,
        "remove file left by failed cleanup");

    injected = *ops;
    injected.read_at = fail_header_read;
    isam_env_set_io_ops(env, &injected);
    check(isam_env_bind(env, directory) == success, "open read failing env");
    result = isam_file_bind(p, env, "data");
    check(result == failure && errno == EIO, "header read failure");
    check(isam_env_unbind(env) == success, "close read failing env");
    injected = *ops;
    injected.close = fail_file_close;
    isam_env_set_io_ops(env, &injected);
    check(isam_env_bind(env, directory) == success, "open close failing env");
    struct isam_file *built = isam_file_build(env, "failed", schema);
    check(built != NULL, "build does not close either component");
    check(!isam_file_close(built) && errno == EIO, "late close error");
    check(unlink(failed_path) == 0, "remove built data");
    check(snprintf(failed_path, sizeof failed_path, "%s/failed.idx", directory) > 0,
        "built index path");
    check(unlink(failed_path) == 0, "remove built index");
    check(isam_file_bind(p, env, "data") == success, "open before close failure");
    result = isam_file_unbind(p);
    check(result == failure && errno == EIO, "file close error");
    check(isam_env_unbind(env) == success, "close env after failed file close");

    closed = 0;
    injected.context = &closed;
    injected.close = fail_second_close;
    check(isam_env_bind(env, directory) && isam_file_bind(p, env, "data"),
        "open before data close error");
    check(!isam_file_unbind(p) && errno == ENOSPC && closed == 2,
        "data close error after successful index close");
    check(isam_env_unbind(env) == success, "release environment after close error");

    isam_env_set_io_ops(env, ops);
    check(isam_env_bind(env, directory) == success, "reopen data env");
    check(isam_file_bind(p, env, "data") == success,
        "reopen after failed open");
    check(isam_file_unbind(p) == success, "close reopened data file");

    check(isam_io_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd) == success,
        "open data for corruption test");
    unsigned char byte = 1;
    const off_t offsets[] = {128, 26751, 26752, 32767};
    const unsigned char zero = 0;
    for (size_t i = 0; i < sizeof offsets / sizeof offsets[0]; i++) {
        check(isam_io_write_exact(ops, fd, offsets[i], &byte, 1) == success,
            "damage data prefix");
        check(!isam_file_bind(p, env, "data") && errno == EIO,
            "open accepted damaged data prefix");
        check(isam_io_write_exact(ops, fd, offsets[i], &zero, 1) == success,
            "restore data prefix");
    }

    check(isam_file_bind(p, env, "data") && isam_file_unbind(p),
        "retry open after restoring data prefix");
    check(isam_io_write_exact(ops, fd, 32768, &byte, 1) == success,
        "create partial slot");
    check(isam_io_close(ops, fd) == success, "close damaged file");
    result = isam_file_bind(p, env, "data");
    check(result == failure && errno == EIO, "reject partial slot");
    check(isam_env_unbind(env) == success, "close data env again");
    isam_file_free(p);
    isam_env_free(env);
    isam_schema_free(schema);
    isam_schema_free(varlen);
    check(isam_io_unlink(ops, path) == success, "remove damaged data file");
    remove_index(directory);
    check(rmdir(directory) == 0, "remove data directory");
    puts("ISAM data file lifecycle and metadata I/O: OK");
}

struct insert_fixture {
    int size_fd;
    int size_error;
    int read_error;
    size_t reject_size;
    off_t fake_size;
    size_t budget;
    size_t max_write;
    size_t writes;
};

static status_t insert_fixture_size(void *context, int fd, off_t *out_size)
{
    assert(context != NULL);
    assert(fd >= 0);
    assert(out_size != NULL);

    struct insert_fixture *p = context;
    if (p->size_error != 0)
        return fail(p->size_error);

    if (p->fake_size != 0 && fd == p->size_fd) {
        *out_size = p->fake_size;
        return success;
    }

    return isam_io_get_size(isam_io_posix_ops(), fd, out_size);
}

static status_t insert_fixture_write(void *context, int fd, off_t offset,
    const void *src, size_t srclen, size_t *out_nwritten)
{
    assert(context != NULL);
    assert(fd >= 0 && offset >= 0);
    assert(src != NULL && srclen > 0 && out_nwritten != NULL);

    struct insert_fixture *p = context;
    p->writes++;
    if (p->budget == 0)
        return fail(ENOSPC);

    if (srclen > p->budget)
        srclen = p->budget;

    if (srclen > p->max_write)
        srclen = p->max_write;

    if (!isam_io_write_at(isam_io_posix_ops(), fd, offset, src, srclen,
        out_nwritten))
        return failure;

    p->budget -= *out_nwritten;
    return success;
}

static void check_slot_bytes(const char *path,
    const unsigned char *expected, size_t len)
{
    assert(path != NULL && expected != NULL);
    assert(len > 0 && len <= 32);

    int fd = open(path, O_RDONLY);
    check(fd >= 0, "open raw insert file");
    struct stat st;
    check(fstat(fd, &st) == 0 && st.st_size == 32768 + (off_t)len,
        "insert file size");
    unsigned char bytes[32768 + 32];
    size_t total = 32768 + len;
    check(pread(fd, bytes, total, 0) == (ssize_t)total,
        "read raw insert bytes");
    static const unsigned char header[32768] = {
        'H', 'I', 'S', 'A', 'M', 'D', 'A', 'T',
        [8] = 3, [12] = 128, [16] = 1, [24] = 4, [32] = 4
    };
    check(memcmp(bytes, header, sizeof header) == 0,
        "insert preserves header");
    check(memcmp(bytes + sizeof header, expected, len) == 0,
        "insert slot bytes");
    check(close(fd) == 0, "close raw insert file");
}

static status_t unique_sync_error(void *context, int fd)
{
    assert(context != NULL && fd >= 0);

    (void)context;
    (void)fd;
    return fail(EIO);
}

static void check_unique_ids(void)
{
    char dir[] = "./isam-id-XXXXXX";
    check(mkdtemp(dir) != NULL, "create ID directory");
    struct isam_env *env = isam_env_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    struct isam_file *p = isam_file_new();
    struct isam_file *other = isam_file_new();
    check(env && schema && p && other, "allocate ID objects");
    struct insert_fixture fixture = { .budget = SIZE_MAX,
        .max_write = SIZE_MAX };
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.context = &fixture;
    ops.write_at = insert_fixture_write;
    isam_env_set_io_ops(env, &ops);
    check(isam_env_bind(env, dir) && build_and_close(env, "data", schema)
        && build_and_close(env, "other", schema), "create ID files");
    check(isam_file_bind(p, env, "data") &&
        isam_file_bind(other, env, "data"), "open ID handles");

    uint64_t id = 0;
    uint64_t slot = 0;
    check(isam_unique_id(p, &id) && id == 1, "first application ID");
    check(isam_record_insert(p, "test", &slot) && slot == 1 &&
        isam_record_delete(p, slot), "release first slot");
    check(isam_unique_id(other, &id) && id == 2 &&
        isam_record_insert(other, "next", &slot) && slot == 1,
        "new application ID despite physical reuse");
    check(isam_unique_id(p, &id) && id == 3, "alternate ID handles");
    size_t cached_writes = fixture.writes;
    ops.read_at = fail_header_read;
    ops.sync = unique_sync_error;
    check(isam_set_unique(other, 8) && isam_set_unique(p, 5) &&
        isam_unique_id(p, &id) && id == 8, "share floor inside reserved range");
    for (uint64_t i = 9; i <= 16; i++)
        check(isam_unique_id(i % 2 ? other : p, &id) && id == i,
            "issue from shared block without I/O");

    check(!isam_unique_id(other, &id) && errno == EIO && id == 16 &&
        fixture.writes == cached_writes, "first refill needs a header read");
    ops.read_at = isam_io_posix_ops()->read_at;
    ops.sync = isam_io_posix_ops()->sync;
    check(isam_unique_id(other, &id) && id == 17 &&
        fixture.writes == cached_writes + 1, "retry refill");
    check(isam_file_unbind(other) && isam_file_bind(other, env, "other")
        && isam_unique_id(other, &id) && id == 1, "independent file IDs");
    check(isam_unique_id(p, &id) && id == 18, "one close keeps the block");
    check(isam_file_unbind(p) && isam_file_bind(p, env, "data") &&
        isam_unique_id(p, &id) && id == 33, "last close discards the tail");
    check(isam_set_unique(p, 49) && isam_unique_id(p, &id) && id == 49,
        "set floor exactly one past the block");

    fixture.max_write = 1;
    check(isam_set_unique(p, 10000) && isam_set_unique(p, 2),
        "raise ID floor without rewind");
    unsigned char counter[16];
    const unsigned char expected[16] = { 15, 39, [8] = 15, 39 };
    check(isam_io_read_exact(&ops, p->dat_fd, 40, counter, sizeof counter)
        && memcmp(counter, expected, sizeof counter) == 0,
        "both copies store 9999 little endian");
    check(isam_file_unbind(p) && isam_file_bind(p, env, "data") &&
        isam_unique_id(p, &id) && id == 10000, "persist ID floor");
    check(isam_set_unique(p, UINT64_MAX - 2) && isam_unique_id(p, &id) &&
        id == UINT64_MAX - 2 && isam_unique_id(p, &id) && id == UINT64_MAX - 1,
        "short final reservation");
    check(isam_set_unique(p, UINT64_MAX) && isam_unique_id(p, &id) &&
        id == UINT64_MAX, "last application ID");
    id = 42;
    check(isam_set_unique(p, 1) && !isam_unique_id(p, &id) &&
        errno == EOVERFLOW && id == 42, "exhaustion cannot wrap");

    check(isam_set_unique(other, 17) == success, "consume first block");
    ops.read_at = fail_header_read;
    check(!isam_unique_id(other, &id) && errno == EIO && id == 42,
        "ID read failure");
    size_t writes = fixture.writes;
    check(!isam_set_unique(other, 100) && errno == EIO &&
        fixture.writes == writes, "failed read must not advance ID floor");
    ops.read_at = isam_io_posix_ops()->read_at;

    /* A valid header can still disagree with the open handle. */
    unsigned char saved[ISAM_DAT_HEADER_LEN], changed[ISAM_DAT_HEADER_LEN];
    check(isam_io_read_exact(&ops, other->dat_fd, 0, saved, sizeof saved) &&
        isam_dat_header_encode(changed, sizeof changed, 4) &&
        isam_io_write_exact(&ops, other->dat_fd, 0, changed, sizeof changed),
        "substitute matching copies below reservation");
    writes = fixture.writes;
    check(!isam_unique_id(other, &id) && errno == EIO && id == 42 &&
        fixture.writes == writes, "never rewind active pair");
    check(isam_dat_header_encode(changed, sizeof changed, 8) &&
        isam_io_write_exact(&ops, other->dat_fd, 0, changed, sizeof changed),
        "replace record length");
    writes = fixture.writes;
    check(!isam_unique_id(other, &id) && errno == EIO && id == 42 &&
        fixture.writes == writes, "reject changed record length on ID read");
    check(!isam_set_unique(other, 100) && errno == EIO &&
        fixture.writes == writes, "reject changed record length on ID update");
    check(isam_io_write_exact(&ops, other->dat_fd, 0, saved, sizeof saved) &&
        isam_unique_id(other, &id) && id == 17, "ID sequence after header restore");
    check(isam_set_unique(other, 33) == success, "force next refill");
    id = 42;
    ops.sync = unique_sync_error;
    check(!isam_unique_id(other, &id) && errno == EIO && id == 42,
        "ID sync failure does not publish");
    check(!isam_set_unique(other, 1) && errno == EIO, "failed sync stops ID calls");
    check(isam_file_unbind(other) && isam_file_bind(other, env, "other"),
        "reopen fixture after completed write and injected sync error");
    ops.sync = isam_io_posix_ops()->sync;
    check(isam_unique_id(other, &id) && id == 49, "skip unconfirmed block");
    ops.sync = unique_sync_error;
    check(!isam_set_unique(other, 100) && errno == EIO &&
        !isam_unique_id(other, &id) && errno == EIO && id == 49,
        "failed floor sync prevents cached issue");
    id = 42;
    check(isam_file_unbind(other) && build_and_close(env, "torn", schema) &&
        isam_file_bind(other, env, "torn"), "independent torn ID fixture");
    ops.sync = isam_io_posix_ops()->sync;
    fixture.budget = 8;
    check(!isam_unique_id(other, &id) && errno == ENOSPC && id == 42,
        "ID write failed between copies");
    check(!isam_unique_id(other, &id) && errno == EIO && id == 42,
        "never allocate from inconsistent copies");
    check(isam_file_unbind(other) && !isam_file_bind(other, env, "torn")
        && errno == EIO, "reject corrupt ID on reopen");
    check(isam_file_unbind(p) && isam_env_unbind(env), "close ID files");
    isam_file_free(other);
    isam_file_free(p);
    isam_schema_free(schema);
    isam_env_free(env);

    int fd = open(dir, O_RDONLY | O_DIRECTORY);
    check(fd >= 0 && unlinkat(fd, "data.dat", 0) == 0 &&
        unlinkat(fd, "data.idx", 0) == 0 && unlinkat(fd, "other.dat", 0) == 0
        && unlinkat(fd, "torn.dat", 0) == 0 && unlinkat(fd, "torn.idx", 0) == 0
        && unlinkat(fd, "other.idx", 0) == 0 && close(fd) == 0 &&
        rmdir(dir) == 0, "remove ID files");
    puts("ISAM application IDs, slot reuse, exhaustion and I/O errors: OK");
}

static void check_pair_failures(void)
{
    char dir[] = "./isam-fault-XXXXXX";
    check(mkdtemp(dir) != NULL, "pair fault directory");
    char dat[sizeof dir + sizeof "/data.dat"];
    char idx[sizeof dir + sizeof "/data.idx"];
    check(snprintf(dat, sizeof dat, "%s/data.dat", dir) > 0, "fault data path");
    check(snprintf(idx, sizeof idx, "%s/data.idx", dir) > 0, "fault index path");

    struct isam_env *env = isam_env_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    struct isam_file *p = isam_file_new();
    check(env && schema && p, "allocate pair fault objects");
    struct insert_fixture fixture = { .budget = 128, .max_write = SIZE_MAX };
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.context = &fixture;
    ops.write_at = insert_fixture_write;
    isam_env_set_io_ops(env, &ops);
    check(isam_env_bind(env, dir) == success, "open pair fault environment");
    check(!isam_file_build(env, "data", schema) && errno == ENOSPC,
        "fail extending data prefix");
    check(access(dat, F_OK) == -1 && errno == ENOENT &&
        access(idx, F_OK) == -1 && errno == ENOENT, "remove short prefix");
    for (size_t page = 0; page < 3; page++) {
        fixture.budget = 130 + page * ISAM_IDX_PAGE_SIZE;
        check(!isam_file_build(env, "data", schema) && errno == ENOSPC,
            "fail during dictionary or stack initialization");
        check(access(dat, F_OK) == -1 && errno == ENOENT &&
            access(idx, F_OK) == -1 && errno == ENOENT, "remove both new files");
    }

    /* Clear one record top, then write the payload and live byte. */
    enum { popped = ISAM_IDX_PAGE_SIZE };
    const size_t budgets[] = {0, 1, popped - 1, popped, popped + 2, popped + 4};
    const unsigned char old[] = {1, 2, 3, 4};
    const unsigned char data[] = {7, 6, 5, 4};
    for (size_t i = 0; i < sizeof budgets / sizeof budgets[0]; i++) {
        fixture.budget = SIZE_MAX;
        uint64_t id;
        check(build_and_close(env, "data", schema) &&
            isam_file_bind(p, env, "data") &&
            isam_record_insert(p, old, &id) && id == 1 &&
            isam_record_insert(p, data, &id) && id == 2 &&
            isam_record_delete(p, 1), "prepare pair fault case");
        fixture.budget = budgets[i];
        id = 99;
        status_t result = isam_record_insert(p, data, &id);
        if (result != failure || errno != ENOSPC || id != 99)
            fprintf(stderr, "reuse failure at budget %zu\n", budgets[i]);

        check(!result && errno == ENOSPC && id == 99,
            "reuse failure preserves output");
        unsigned char row[4];
        check(!isam_record_get(p, 2, row) && errno == EIO,
            "failed reuse blocks even a live neighbor");
        unsigned char expected[] = {0, 1, 2, 3, 4, 1, 7, 6, 5, 4};
        if (budgets[i] > popped)
            memcpy(expected + 1, data, budgets[i] - popped);

        check_slot_bytes(dat, expected, sizeof expected);
        check(isam_file_unbind(p) && unlink(dat) == 0 && unlink(idx) == 0,
            "discard failed pair");
    }

    fixture.budget = SIZE_MAX;
    uint64_t id;
    check(build_and_close(env, "data", schema) == success,
        "create pair for delete fault");
    check(isam_file_bind(p, env, "data") == success,
        "open pair for delete fault");
    check(isam_record_insert(p, data, &id) == success,
        "insert record for delete fault");
    check(id == 1, "unexpected record ID before delete fault");
    fixture.budget = 1;
    check(!isam_record_delete(p, id) && errno == ENOSPC,
        "report index failure after delete");
    const unsigned char deleted[5] = {0, 7, 6, 5, 4};
    check_slot_bytes(dat, deleted, sizeof deleted);
    check(!isam_record_delete(p, id) && errno == EIO,
        "stop after index failure following data write");
    check(isam_file_unbind(p) && isam_env_unbind(env), "close delete fault");
    isam_file_free(p);
    isam_schema_free(schema);
    isam_env_free(env);
    check(unlink(dat) == 0 && unlink(idx) == 0 && rmdir(dir) == 0,
        "remove pair fault files");
    puts("ISAM paired create, delete and reuse write failures: OK");
}

/* Only for injected failures where the test verified the bytes and
 * knows the backend wrote nothing. Reopening is not recovery. */
static void reopen_unchanged(struct isam_file *p)
{
    assert(p != NULL && p->env != NULL);

    struct isam_env *env = p->env;
    uint64_t id = 0;
    check(!isam_unique_id(p, &id) && errno == EIO && id == 0,
        "reject access after failed first write");
    check(isam_file_unbind(p) && isam_file_bind(p, env, "data"),
        "reopen verified unchanged fixture");
}

static void check_record_insert(void)
{
    char directory[] = "./isam-insert-XXXXXX";
    check(mkdtemp(directory) != NULL, "create insert test directory");
    char path[sizeof directory + sizeof "/data.dat"];
    int len = snprintf(path, sizeof path, "%s/data.dat", directory);
    check(len > 0 && (size_t)len < sizeof path, "insert test path");

    struct isam_env *env = isam_env_new();
    struct isam_file *p = isam_file_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    check(env != NULL && p != NULL && schema != NULL, "allocate insert objects");
    struct insert_fixture fixture = {
        .budget = SIZE_MAX,
        .max_write = SIZE_MAX
    };
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.context = &fixture;
    ops.get_size = insert_fixture_size;
    ops.write_at = insert_fixture_write;
    isam_env_set_io_ops(env, &ops);
    check(isam_env_bind(env, directory) == success, "open insert env");
    check(build_and_close(env, "data", schema) == success,
        "create insert file");
    check(isam_file_bind(p, env, "data") == success, "open insert file");

    const unsigned char first[] = {0xde, 0xad, 0xbe, 0xef};
    const unsigned char second[] = {0x11, 0x22, 0x33, 0x44};
    const unsigned char expected[] = {
        1, 0xde, 0xad, 0xbe, 0xef,
        1, 0x11, 0x22, 0x33, 0x44,
        1, 0xde, 0xad, 0xbe, 0xef,
        1, 0x11, 0x22
    };
    uint64_t id = 99;
    check(isam_record_insert(p, first, &id) == success
        && id == 1, "insert first record");
    check_slot_bytes(path, expected, 5);
    check(isam_file_unbind(p) == success, "close after insert");
    check(isam_file_bind(p, env, "data") == success, "reopen for append");

    fixture.max_write = 1;
    check(isam_record_insert(p, second, &id) == success
        && id == 2, "append second record with short writes");
    check_slot_bytes(path, expected, 10);
    fixture.max_write = SIZE_MAX;

    size_t writes = fixture.writes;
    id = 99;
    fixture.size_error = EACCES;
    status_t result = isam_record_insert(p, first, &id);
    check(result == failure && errno == EACCES && id == 99,
        "insert size failure");
    fixture.size_error = 0;
    fixture.size_fd = p->dat_fd;
    fixture.fake_size = ISAM_DAT_PREFIX_LEN + 9;
    result = isam_record_insert(p, first, &id);
    check(result == failure && errno == EIO && id == 99,
        "insert rejects inconsistent geometry");
    if (sizeof(off_t) == sizeof(int64_t)) {
        fixture.fake_size = INT64_MAX - (INT64_MAX - ISAM_DAT_PREFIX_LEN) % 5;
        result = isam_record_insert(p, first, &id);
        check(result == failure && errno == EOVERFLOW && id == 99,
            "insert end offset overflow");
    }

    fixture.fake_size = 0;
    check(fixture.writes == writes, "invalid allocation performed write");
    fixture.budget = 0;
    result = isam_record_insert(p, first, &id);
    check(result == failure && errno == ENOSPC && id == 99,
        "insert write failure before progress");
    check_slot_bytes(path, expected, 10);
    reopen_unchanged(p);

    fixture.budget = SIZE_MAX;
    check(isam_record_insert(p, first, &id) == success
        && id == 3, "retry insert after no progress");
    check_slot_bytes(path, expected, 15);

    fixture.budget = 3;
    id = 99;
    result = isam_record_insert(p, second, &id);
    check(result == failure && errno == ENOSPC && id == 99,
        "insert partial write failure");
    check_slot_bytes(path, expected, sizeof expected);
    writes = fixture.writes;
    fixture.budget = SIZE_MAX;
    result = isam_record_insert(p, first, &id);
    check(result == failure && errno == EIO && id == 99,
        "insert after partial slot");
    check(fixture.writes == writes, "append to partial slot dispatched write");
    check(isam_file_unbind(p) == success, "close partial insert file");
    result = isam_file_bind(p, env, "data");
    check(result == failure && errno == EIO, "reopen partial insert file");

    isam_file_free(p);
    check(isam_env_unbind(env) == success, "close insert env");
    isam_env_free(env);
    isam_schema_free(schema);
    check(unlink(path) == 0, "remove insert file");
    remove_index(directory);
    check(rmdir(directory) == 0, "remove insert directory");
    puts("ISAM fixed-length record insert and failure handling: OK");
}

struct get_fixture {
    size_t fail_size_at;
    size_t writes;
    int size_error;
    int read_error;
    size_t budget;
    size_t max_read;
    size_t reads;
    size_t interrupts;
};

static status_t get_fixture_size(void *context, int fd, off_t *out_size)
{
    assert(context != NULL);
    assert(fd >= 0);
    assert(out_size != NULL);

    struct get_fixture *p = context;
    if (p->fail_size_at && --p->fail_size_at == 0)
        return fail(EIO);

    if (p->size_error != 0)
        return fail(p->size_error);

    return isam_io_get_size(isam_io_posix_ops(), fd, out_size);
}

static status_t get_fixture_read(void *context, int fd, off_t offset,
    void *dest, size_t destsize, size_t *out_nread)
{
    assert(context != NULL);
    assert(fd >= 0 && offset >= 0);
    assert(dest != NULL && destsize > 0 && out_nread != NULL);

    struct get_fixture *p = context;
    p->reads++;
    if (p->interrupts > 0) {
        p->interrupts--;
        return fail(EINTR);
    }

    if (p->budget == 0) {
        if (p->read_error != 0)
            return fail(p->read_error);

        *out_nread = 0;
        return success;
    }

    if (destsize > p->budget)
        destsize = p->budget;

    if (destsize > p->max_read)
        destsize = p->max_read;

    if (!isam_io_read_at(isam_io_posix_ops(), fd, offset, dest,
        destsize, out_nread))
        return failure;

    p->budget -= *out_nread;
    return success;
}

static void check_get_error(struct isam_file *p, uint64_t id,
    int expected)
{
    assert(p != NULL);
    assert(expected != 0);

    unsigned char dest[8];
    memset(dest, 0xaa, sizeof dest);
    status_t result = isam_record_get(p, id, dest);
    check(result == failure && errno == expected, "get error result");
    for (size_t i = 0; i < sizeof dest; i++)
        check(dest[i] == 0xaa, "get error leaves destination unchanged");
}

static void check_record_get(void)
{
    char directory[] = "./isam-get-XXXXXX";
    check(mkdtemp(directory) != NULL, "create get test directory");
    char path[sizeof directory + sizeof "/data.dat"];
    int n = snprintf(path, sizeof path, "%s/data.dat", directory);
    check(n > 0 && (size_t)n < sizeof path, "get test path");

    struct isam_env *env = isam_env_new();
    struct isam_file *p = isam_file_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    check(env != NULL && p != NULL && schema != NULL, "allocate get objects");
    struct get_fixture fixture = {
        .budget = SIZE_MAX,
        .max_read = SIZE_MAX
    };
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.context = &fixture;
    ops.get_size = get_fixture_size;
    ops.read_at = get_fixture_read;
    isam_env_set_io_ops(env, &ops);
    check(isam_env_bind(env, directory) == success, "open get env");
    check(build_and_close(env, "data", schema) == success,
        "create get file");
    check(isam_file_bind(p, env, "data") == success, "open get file");

    size_t reads = fixture.reads;
    check_get_error(p, 1, ENOENT);
    check(fixture.reads == reads, "get from empty file must not read");

    const unsigned char first[] = {0xde, 0xad, 0xbe, 0xef};
    const unsigned char second[] = {0x11, 0x22, 0x33, 0x44};
    const unsigned char expected[] = {
        1, 0xde, 0xad, 0xbe, 0xef, 1, 0x11, 0x22, 0x33, 0x44
    };
    uint64_t id;
    check(isam_record_insert(p, first, &id) == success
        && id == 1, "insert first get record");
    check(isam_record_insert(p, second, &id) == success
        && id == 2, "insert second get record");

    unsigned char dest[8];
    memset(dest, 0xaa, sizeof dest);
    check(isam_record_get(p, 2, dest) == success, "get second record");
    check(memcmp(dest, second, sizeof second) == 0, "get second bytes");
    for (size_t i = sizeof second; i < sizeof dest; i++)
        check(dest[i] == 0xaa, "get leaves buffer tail untouched");

    check(isam_file_unbind(p) == success, "close before get reopen");
    check(isam_file_bind(p, env, "data") == success, "reopen get file");
    fixture.max_read = 2;
    fixture.interrupts = 2;
    reads = fixture.reads;
    check(isam_record_get(p, 1, dest) == success, "get first record after reopen");
    check(memcmp(dest, first, sizeof first) == 0, "get first bytes");
    check(fixture.reads == reads + 5 && fixture.interrupts == 0,
        "get retries EINTR and short reads");

    reads = fixture.reads;
    check_get_error(p, 0, ENOENT);
    check_get_error(p, 3, ENOENT);
    check_get_error(p, UINT64_MAX, ENOENT);
    fixture.size_error = EACCES;
    check_get_error(p, 1, EACCES);
    fixture.size_error = 0;
    check(fixture.reads == reads, "no slot reads for absent IDs or size failure");

    fixture.budget = 0;
    fixture.read_error = EACCES;
    check_get_error(p, 1, EACCES);
    fixture.read_error = 0;
    check_get_error(p, 1, EIO);

    fixture.budget = 1;
    fixture.read_error = EACCES;
    check_get_error(p, 1, EACCES);
    fixture.budget = 3;
    fixture.read_error = 0;
    memset(dest, 0xaa, sizeof dest);
    status_t result = isam_record_get(p, 1, dest);
    check(result == failure && errno == EIO,
        "get unexpected EOF after partial payload");
    check(memcmp(dest, first, 2) == 0 && dest[2] == 0xaa,
        "get partial payload allowed on I/O failure");
    fixture.budget = SIZE_MAX;

    int fd = open(path, O_RDWR);
    check(fd >= 0, "open get file for corruption test");
    const unsigned char bad_states[] = {2, 255};
    for (size_t i = 0; i < sizeof bad_states; i++) {
        check(pwrite(fd, &bad_states[i], 1, ISAM_DAT_PREFIX_LEN) == 1,
            "corrupt first slot state");
        reads = fixture.reads;
        check_get_error(p, 1, EIO);
        check(fixture.reads == reads + 1, "bad state must not read payload");
    }

    const unsigned char live = 1;
    check(pwrite(fd, &live, 1, ISAM_DAT_PREFIX_LEN) == 1, "restore first slot state");
    check_slot_bytes(path, expected, sizeof expected);
    check(ftruncate(fd, ISAM_DAT_PREFIX_LEN + 9) == 0, "truncate last get slot");
    reads = fixture.reads;
    check_get_error(p, 1, EIO);
    check(fixture.reads == reads, "bad geometry must not read");
    check(close(fd) == 0, "close raw get file");
    check(isam_file_unbind(p) == success, "close get file");
    isam_file_free(p);
    check(isam_env_unbind(env) == success, "close get env");
    isam_env_free(env);
    isam_schema_free(schema);
    check(unlink(path) == 0, "remove get file");
    remove_index(directory);
    check(rmdir(directory) == 0, "remove get directory");
    puts("ISAM fixed-length record retrieval and failure handling: OK");
}

static status_t update_fixture_read(void *context, int fd, off_t offset,
    void *dest, size_t destsize, size_t *out_nread)
{
    assert(context != NULL);
    assert(fd >= 0 && offset >= 0);
    assert(dest != NULL && destsize > 0 && out_nread != NULL);

    struct insert_fixture *p = context;
    if (destsize == p->reject_size)
        return fail(EACCES);

    if (p->read_error != 0)
        return fail(p->read_error);

    return isam_io_read_at(isam_io_posix_ops(), fd, offset, dest,
        destsize, out_nread);
}

static void check_record_update(void)
{
    char directory[] = "./isam-update-XXXXXX";
    check(mkdtemp(directory) != NULL, "create update test directory");
    char path[sizeof directory + sizeof "/data.dat"];
    int n = snprintf(path, sizeof path, "%s/data.dat", directory);
    check(n > 0 && (size_t)n < sizeof path, "update test path");

    struct isam_env *env = isam_env_new();
    struct isam_file *p = isam_file_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    check(env != NULL && p != NULL && schema != NULL, "allocate update objects");
    struct insert_fixture fixture = {
        .budget = SIZE_MAX,
        .max_write = SIZE_MAX
    };
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.context = &fixture;
    ops.get_size = insert_fixture_size;
    ops.read_at = update_fixture_read;
    ops.write_at = insert_fixture_write;
    isam_env_set_io_ops(env, &ops);
    check(isam_env_bind(env, directory) == success, "open update env");
    check(build_and_close(env, "data", schema) == success,
        "create update file");
    check(isam_file_bind(p, env, "data") == success, "open update file");

    const unsigned char first[] = {1, 2, 3, 4};
    const unsigned char second[] = {5, 6, 7, 8};
    const unsigned char replacement[] = {9, 10, 11, 12};
    const unsigned char expected[] = {1, 9, 10, 11, 12, 1, 5, 6, 7, 8};
    const unsigned char partial[] = {1, 1, 2, 11, 12, 1, 5, 6, 7, 8};

    status_t result = isam_record_update(p, 1, replacement);
    check(result == failure && errno == ENOENT, "update empty file");

    uint64_t id;
    check(isam_record_insert(p, first, &id) == success
        && id == 1, "insert first update record");
    check(isam_record_insert(p, second, &id) == success
        && id == 2, "insert second update record");

    fixture.max_write = 1;
    size_t writes = fixture.writes;
    check(isam_record_update(p, 1, replacement) == success,
        "update record with short writes");
    check(fixture.writes == writes + sizeof replacement,
        "update writes only payload bytes");
    check_slot_bytes(path, expected, sizeof expected);
    check(isam_file_unbind(p) == success, "close updated file");
    check(isam_file_bind(p, env, "data") == success, "reopen updated file");
    unsigned char dest[4];
    check(isam_record_get(p, 1, dest) == success
        && memcmp(dest, replacement, sizeof dest) == 0,
        "read updated record after reopen");
    check(isam_record_get(p, 2, dest) == success
        && memcmp(dest, second, sizeof dest) == 0,
        "read unchanged neighbor");

    writes = fixture.writes;
    const uint64_t absent[] = {0, 3, UINT64_MAX};
    for (size_t i = 0; i < sizeof absent / sizeof absent[0]; i++) {
        result = isam_record_update(p, absent[i], first);
        check(result == failure && errno == ENOENT, "update absent ID");
    }
    fixture.size_error = EACCES;
    result = isam_record_update(p, 1, first);
    check(result == failure && errno == EACCES, "update size failure");
    fixture.size_error = 0;
    fixture.read_error = EACCES;
    result = isam_record_update(p, 1, first);
    check(result == failure && errno == EACCES, "update state read failure");
    fixture.read_error = 0;
    fixture.size_fd = p->dat_fd;
    fixture.fake_size = ISAM_DAT_PREFIX_LEN + 9;
    result = isam_record_update(p, 1, first);
    check(result == failure && errno == EIO, "update partial slot geometry");
    fixture.fake_size = 0;
    int fd = open(path, O_RDWR);
    check(fd >= 0, "open raw update file");
    const unsigned char invalid = 255;
    check(pwrite(fd, &invalid, 1, ISAM_DAT_PREFIX_LEN) == 1, "corrupt update state");
    result = isam_record_update(p, 1, first);
    check(result == failure && errno == EIO, "update invalid state");
    const unsigned char live = 1;
    check(pwrite(fd, &live, 1, ISAM_DAT_PREFIX_LEN) == 1, "restore update state");
    check(close(fd) == 0, "close raw update file");
    check(fixture.writes == writes, "invalid update must not write");
    check_slot_bytes(path, expected, sizeof expected);

    fixture.budget = 0;
    result = isam_record_update(p, 1, first);
    check(result == failure && errno == ENOSPC, "update write failure");
    check_slot_bytes(path, expected, sizeof expected);
    reopen_unchanged(p);
    fixture.budget = 2;
    result = isam_record_update(p, 1, first);
    check(result == failure && errno == ENOSPC, "update partial write failure");
    check_slot_bytes(path, partial, sizeof partial);
    fixture.budget = SIZE_MAX;
    check(!isam_record_update(p, 1, replacement) && errno == EIO,
        "reject retry after partial update");
    check_slot_bytes(path, partial, sizeof partial);
    check(isam_file_unbind(p) == success, "close update file");
    check(isam_check(env, path) == success, "check updated file");
    isam_file_free(p);
    check(isam_env_unbind(env) == success, "close update env");
    isam_env_free(env);
    isam_schema_free(schema);
    check(unlink(path) == 0, "remove update file");
    remove_index(directory);
    check(rmdir(directory) == 0, "remove update directory");
    puts("ISAM fixed-length record update and failure handling: OK");
}

static void check_current(struct isam_cursor *p, uint64_t expected_id,
    uint32_t expected_value)
{
    assert(p != NULL && expected_id > 0);

    uint64_t id = 0;
    uint32_t value = 0;
    check(isam_cursor_read(p, &value, &id, ISAM_CURR) == success,
        "cursor get");
    check(id == expected_id && value == expected_value,
        "cursor position and payload");
}

static void check_cursor_error(struct isam_cursor *p, int cause)
{
    assert(p != NULL && cause != 0);

    uint64_t id = UINT64_MAX;
    uint32_t value = 0;
    check(!isam_cursor_read(p, &value, &id, ISAM_CURR) && errno == cause,
        "cursor get error");
    check(id == UINT64_MAX, "preserve cursor ID");
}

static void check_cursor_reads(struct isam_cursor *p, struct get_fixture *io)
{
    assert(p != NULL && io != NULL);

    uint32_t data;

    check_current(p, 2, 2);
    io->size_error = EACCES;
    check(!isam_cursor_read(p, &data, NULL, ISAM_LAST) && errno == EACCES,
        "cursor size failure");
    io->size_error = 0;
    check_current(p, 2, 2);
    io->budget = 1;
    io->read_error = EACCES;
    check(!isam_cursor_read(p, &data, NULL, ISAM_NEXT) && errno == EACCES,
        "cursor read failure after skipping hole");
    io->budget = SIZE_MAX;
    check_current(p, 2, 2);
    io->budget = 2;
    check_cursor_error(p, EACCES);
    io->budget = SIZE_MAX;
    io->interrupts = 2;
    io->max_read = 1;
    check_current(p, 2, 2);
    io->max_read = SIZE_MAX;
    io->read_error = 0;
}

static void check_cursor_damage(struct isam_cursor *p, struct isam_file *file)
{
    assert(p != NULL && file != NULL && file->dat_fd >= 0);

    const struct isam_io_ops *ops = isam_io_posix_ops();
    const off_t third = ISAM_DAT_PREFIX_LEN + 10;
    uint32_t data;
    unsigned char state = 99;
    check(isam_io_write_exact(ops, file->dat_fd, third, &state, 1) == success,
        "damage third slot");
    check(!isam_cursor_read(p, &data, NULL, ISAM_NEXT) && errno == EIO,
        "reject invalid state");
    check_current(p, 2, 2);
    state = ISAM_DAT_SLOT_DELETED;
    check(isam_io_write_exact(ops, file->dat_fd, third, &state, 1) == success,
        "restore third slot");

    off_t size = ISAM_DAT_PREFIX_LEN + 25;
    check(isam_io_write_exact(ops, file->dat_fd, size, &state, 1) == success,
        "append incomplete slot");
    check(!isam_cursor_read(p, &data, NULL, ISAM_FIRST) && errno == EIO,
        "reject torn slot");
    check(ftruncate(file->dat_fd, size) == 0, "remove incomplete slot");
    check_current(p, 2, 2);
}

static status_t cursor_write(void *context, int fd, off_t offset,
    const void *src, size_t srclen, size_t *out_nwritten)
{
    assert(context != NULL && fd >= 0 && offset >= 0);
    assert(src != NULL && srclen > 0 && out_nwritten != NULL);

    struct get_fixture *p = context;
    p->writes++;
    return isam_io_write_at(isam_io_posix_ops(), fd, offset,
        src, srclen, out_nwritten);
}

static void check_reuse_reads(struct isam_file *file, struct get_fixture *io)
{
    assert(file != NULL && file->dat_fd >= 0 && file->idx_fd >= 0);
    assert(io != NULL && !io->read_error && !io->fail_size_at);
    assert(io->max_read == SIZE_MAX && !io->interrupts);

    /* Peek reads the fixed record top. Reuse then
     * rechecks data size and reads only the state before pop. */
    const size_t peek = ISAM_IDX_PAGE_SIZE;
    const size_t budgets[] = {0, peek - 1, peek, peek + 1, peek + 3};
    size_t writes = io->writes;
    size_t saved = io->budget;
    uint32_t value = 55;
    io->read_error = EACCES;
    for (size_t i = 0; i < sizeof budgets / sizeof budgets[0]; i++) {
        io->budget = budgets[i];
        uint64_t id = 99;
        check(!isam_record_insert(file, &value, &id) &&
            errno == EACCES && id == 99 && !io->budget && io->writes == writes,
            "reuse read failure before pop");
    }

    io->budget = saved;
    io->read_error = 0;
    io->fail_size_at = 3; /* Data, index, data again. */
    uint64_t id = 99;
    check(!isam_record_insert(file, &value, &id) &&
        errno == EIO && !io->fail_size_at && id == 99 && io->writes == writes,
        "reuse size recheck failure before pop");
    check(isam_idx_record_peek(isam_io_posix_ops(), file->idx_fd, 5, &id) &&
        id == 5, "reuse errors preserved the free slot");
}

static void check_cursor_matrix(struct isam_file *file)
{
    assert(file != NULL);

    static const enum isam_mode modes[] = {
        ISAM_FIRST, ISAM_LAST, ISAM_CURR, ISAM_NEXT, ISAM_PREV
    };
    static const int expected[][5] = {
        {2, 4, -ENODATA, -ENODATA, -ENODATA},
        {2, 4, 2, 2, 2},
        {2, 4, 4, 4, 4},
        {2, 4, 2, 4, -ENOENT},
        {2, 4, 4, -ENOENT, 2},
        {2, 4, -ENODATA, -ENODATA, -ENODATA}
    };
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; i++) {
        for (size_t j = 0; j < sizeof modes / sizeof modes[0]; j++) {
            struct isam_cursor *p = isam_cursor_open(file, ISAM_INDEX_PHYSICAL);
            check(p != NULL, "matrix open");
            uint32_t value = 0;
            uint64_t id = 99;
            if (i == 1 || i == 2)
                check(isam_cursor_start(p, NULL, 0,
                    i == 1 ? ISAM_FIRST : ISAM_LAST) == success, "matrix start");
            else if (i >= 3)
                check(isam_cursor_read(p, &value, NULL,
                    i == 3 ? ISAM_FIRST : ISAM_LAST) == success, "matrix position");

            if (i == 5)
                check(!isam_cursor_read(p, &value, NULL, ISAM_NEXT) &&
                    errno == ENOENT, "matrix exhaust");

            int want = expected[i][j];
            status_t rc = isam_cursor_read(p, &value, &id, modes[j]);
            if (want < 0)
                check(!rc && errno == -want && id == 99, "matrix error");
            else
                check(rc && id == (uint64_t)want && value == id, "matrix row");

            check(isam_cursor_close(p) == success, "matrix close");
        }
    }
}

static void check_pending(struct isam_cursor *p, struct get_fixture *io)
{
    assert(p != NULL && io != NULL);

    uint32_t value;
    uint64_t id = 99;
    io->budget = 2;
    io->read_error = EACCES;
    check(isam_cursor_start(p, NULL, 0, ISAM_LAST) && io->budget == 0,
        "start reads state bytes only");
    io->budget = 2;
    check(!isam_cursor_read(p, &value, &id, ISAM_PREV) && errno == EACCES &&
        id == 99, "partial pending payload");
    io->budget = SIZE_MAX;
    io->read_error = 0;
    check(isam_cursor_read(p, &value, &id, ISAM_PREV) && id == 4 &&
        value == 4, "retry pending last");
    io->budget = 3;
    io->read_error = EACCES;
    check(!isam_cursor_read(p, &value, &id, ISAM_PREV) && errno == EACCES &&
        id == 4, "partial moving payload");
    io->budget = SIZE_MAX;
    io->read_error = 0;
    check_current(p, 4, 4);
    check(isam_cursor_read(p, &value, NULL, ISAM_PREV) && value == 2,
        "retry previous without slot output");
    check(!isam_cursor_read(p, &value, NULL, ISAM_PREV) && errno == ENOENT,
        "reverse exhaustion");
    check(isam_cursor_start(p, NULL, 0, ISAM_FIRST) &&
        isam_cursor_read(p, &value, NULL, ISAM_NEXT) && value == 2,
        "restart after exhaustion");
}

static void check_physical_cursors(void)
{
    char directory[] = "./isam-cursor-XXXXXX";
    check(mkdtemp(directory) != NULL, "cursor directory");
    char path[sizeof directory + sizeof "/data.dat"];
    int n = snprintf(path, sizeof path, "%s/data.dat", directory);
    check(n > 0 && (size_t)n < sizeof path, "cursor data path");

    struct isam_env *env = isam_env_new();
    struct isam_file *file = isam_file_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    struct isam_cursor *a = isam_cursor_new();
    struct isam_cursor *b = isam_cursor_new();
    check(env && file && schema && a && b, "cursor allocation");
    struct get_fixture io = { .budget = SIZE_MAX, .max_read = SIZE_MAX };
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.context = &io;
    ops.write_at = cursor_write;
    ops.read_at = get_fixture_read;
    ops.get_size = get_fixture_size;
    isam_env_set_io_ops(env, &ops);
    check(isam_env_bind(env, directory) &&
        build_and_close(env, "data", schema) &&
        isam_file_bind(file, env, "data"), "cursor file setup");
    uint32_t data;
    check(!isam_cursor_bind(a, file, ISAM_INDEX_PRIMARY) && errno == EINVAL, "undefined index");
    check(isam_cursor_bind(a, file, ISAM_INDEX_PHYSICAL) == success, "open first cursor");
    check_cursor_error(a, ENODATA);
    check(!isam_cursor_read(a, &data, NULL, ISAM_NEXT) && errno == ENODATA,
        "unpositioned next");
    check(!isam_cursor_read(a, &data, NULL, ISAM_FIRST) && errno == ENOENT,
        "empty first");
    check(!isam_cursor_read(a, &data, NULL, ISAM_LAST) && errno == ENOENT,
        "empty last");

    uint64_t id = 0;
    for (uint32_t i = 1; i <= 5; i++)
        check(isam_record_insert(file, &i, &id) && id == i,
            "seed cursor slots");

    check(isam_cursor_start(a, NULL, 0, ISAM_FIRST) &&
        isam_record_delete(file, 1) && isam_record_delete(file, 3) &&
        isam_record_delete(file, 5), "cursor holes");
    check_cursor_error(a, ENOENT);
    check(isam_cursor_read(a, &data, NULL, ISAM_NEXT) && data == 2,
        "skip deleted pending slot");
    check_reuse_reads(file, &io);
    size_t writes = io.writes;
    check(isam_cursor_bind(b, file, ISAM_INDEX_PHYSICAL) == success, "open second cursor");
    size_t reads = io.reads;
    const struct isam_schema *view = isam_file_get_schema(file);
    check(view && view != schema && isam_schema_get_min_len(view) == 4,
        "borrow independent schema");
    for (uint32_t i = 1; i <= ISAM_MAX_INDEXES; i++)
        check(isam_schema_get_index(view, i) == NULL, "unindexed file");

    check(!isam_file_unbind(file) && errno == EBUSY, "two cursor references");
    check(isam_file_get_schema(file) == view && io.reads == reads &&
        io.writes == writes, "busy close preserves schema without I/O");
    check(isam_cursor_read(a, &data, NULL, ISAM_FIRST) &&
        isam_cursor_read(b, &data, NULL, ISAM_LAST),
        "opposite starts");
    check_cursor_matrix(file);
    check_pending(a, &io);
    check_cursor_reads(a, &io);
    check_cursor_damage(a, file);
    check_current(b, 4, 4);
    uint32_t value = 0;
    check(isam_record_get(file, 4, &value) == success,
        "independent ordinary read");
    check_current(a, 2, 2);
    check(isam_cursor_read(a, &data, NULL, ISAM_NEXT) &&
        isam_cursor_read(b, &data, NULL, ISAM_PREV),
        "cross cursor paths");
    check_current(a, 4, 4);
    check_current(b, 2, 2);
    check(!isam_cursor_read(a, &data, NULL, ISAM_NEXT) && errno == ENOENT,
        "ascending EOF");
    check(!isam_cursor_read(b, &data, NULL, ISAM_PREV) && errno == ENOENT,
        "descending EOF");
    check_cursor_error(a, ENODATA);
    check(!isam_cursor_read(a, &data, NULL, ISAM_PREV) && errno == ENODATA,
        "prev after EOF");
    check(isam_cursor_read(a, &data, NULL, ISAM_LAST) &&
        isam_cursor_read(b, &data, NULL, ISAM_FIRST),
        "last after EOF");
    check_current(a, 4, 4);
    check_current(b, 2, 2);
    check(isam_cursor_read(a, &data, NULL, ISAM_PREV) &&
        isam_cursor_read(b, &data, NULL, ISAM_NEXT),
        "opposite prev");
    check_current(a, 2, 2);
    check_current(b, 4, 4);
    check(!isam_cursor_read(b, &data, NULL, ISAM_NEXT) && errno == ENOENT,
        "reverse boundary");
    check(isam_cursor_unbind(b) == success, "release second cursor");
    check(!isam_file_unbind(file) && errno == EBUSY, "one cursor reference");
    check(isam_cursor_unbind(a) && isam_file_unbind(file) &&
        isam_file_bind(file, env, "data") &&
        isam_cursor_bind(a, file, ISAM_INDEX_PHYSICAL),
        "reopen file and cursor");
    check(io.writes == writes, "cursor scan wrote to file pair");
    check_cursor_error(a, ENODATA);
    check(isam_cursor_read(a, &data, NULL, ISAM_FIRST) == success,
        "first after reopen");
    value = 55;
    check(isam_record_insert(file, &value, &id) && id == 5, "reuse 5");
    value = 33;
    check(isam_record_insert(file, &value, &id) && id == 3, "reuse 3");
    check_current(a, 2, 2);
    check(isam_cursor_read(a, &data, NULL, ISAM_NEXT) == success,
        "visit reused 3");
    check_current(a, 3, 33);
    check(isam_cursor_read(a, &data, NULL, ISAM_NEXT) == success,
        "reopen scan fourth");
    check_current(a, 4, 4);
    check(isam_cursor_read(a, &data, NULL, ISAM_NEXT) == success,
        "reopen scan fifth");
    check_current(a, 5, 55);
    check(isam_cursor_read(a, &data, NULL, ISAM_PREV) &&
        isam_cursor_read(a, &data, NULL, ISAM_PREV),
        "back to third");
    check_current(a, 3, 33);
    value = 34;
    check(isam_record_update(file, 3, &value) == success, "update current");
    check_current(a, 3, 34);
    check(isam_record_delete(file, 3) == success, "delete current");
    check_cursor_error(a, ENOENT);
    value = 35;
    check(isam_record_insert(file, &value, &id) && id == 3, "reuse current");
    check_current(a, 3, 35);
    check(isam_record_delete(file, 3) &&
        isam_cursor_read(a, &data, NULL, ISAM_NEXT),
        "step from deleted current");
    check_current(a, 4, 4);
    check(isam_cursor_read(a, &data, NULL, ISAM_NEXT) == success,
        "visit reused 5");
    check_current(a, 5, 55);
    /* Remove the entire current slot. Geometry is still valid,
     * but neither direction may treat a lost position as EOF. */
    unsigned char slot[5];
    const off_t last = ISAM_DAT_PREFIX_LEN + 4 * sizeof slot;
    check(isam_io_read_exact(&ops, file->dat_fd, last, slot, sizeof slot) &&
        ftruncate(file->dat_fd, last) == 0, "truncate current slot");
    check(!isam_cursor_read(a, &data, NULL, ISAM_NEXT) && errno == EIO,
        "missing slot on next");
    check(!isam_cursor_read(a, &data, NULL, ISAM_PREV) && errno == EIO,
        "missing slot on prev");
    check(isam_io_write_exact(&ops, file->dat_fd, last, slot, sizeof slot)
        == success, "restore current slot");
    check_current(a, 5, 55);
    check(isam_record_delete(file, 5) && isam_record_delete(file, 4) &&
        isam_cursor_read(a, &data, NULL, ISAM_LAST), "one survivor");
    check_current(a, 2, 2);
    check(!isam_cursor_read(a, &data, NULL, ISAM_PREV) && errno == ENOENT,
        "single reverse EOF");
    check(isam_record_delete(file, 2) == success, "delete final record");
    check(!isam_cursor_read(a, &data, NULL, ISAM_LAST) && errno == ENOENT,
        "all deleted last");
    check(!isam_cursor_read(a, &data, NULL, ISAM_FIRST) && errno == ENOENT,
        "all deleted first");
    check(isam_cursor_unbind(a) && isam_file_unbind(file) &&
        isam_env_unbind(env), "cursor shutdown");
    isam_cursor_free(a);
    isam_cursor_free(b);
    isam_schema_free(schema);
    isam_file_free(file);
    isam_env_free(env);
    remove_index(directory);
    check(unlink(path) == 0 && rmdir(directory) == 0, "cursor cleanup");
    puts("ISAM physical cursors, errors and slot reuse: OK");
}

static void check_record_delete(void)
{
    char directory[] = "./isam-delete-XXXXXX";
    check(mkdtemp(directory) != NULL, "create delete directory");
    char path[sizeof directory + sizeof "/data.dat"];
    int n = snprintf(path, sizeof path, "%s/data.dat", directory);
    check(n > 0 && (size_t)n < sizeof path, "delete test path");

    struct isam_env *env = isam_env_new();
    struct isam_file *p = isam_file_new();
    struct isam_schema *schema = isam_schema_new(4, 4);
    check(env != NULL && p != NULL && schema != NULL, "allocate delete objects");
    struct insert_fixture fixture = {
        .budget = SIZE_MAX,
        .max_write = SIZE_MAX
    };
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.context = &fixture;
    ops.get_size = insert_fixture_size;
    ops.read_at = update_fixture_read;
    ops.write_at = insert_fixture_write;
    isam_env_set_io_ops(env, &ops);
    check(isam_env_bind(env, directory) == success, "open delete env");
    check(build_and_close(env, "data", schema) == success,
        "create delete file");
    check(isam_file_bind(p, env, "data") == success, "open delete file");

    status_t result = isam_record_delete(p, 1);
    check(result == failure && errno == ENOENT, "delete empty file");
    const unsigned char first[] = {1, 2, 3, 4};
    const unsigned char second[] = {5, 6, 7, 8};
    const unsigned char original[] = {1, 1, 2, 3, 4, 1, 5, 6, 7, 8};
    const unsigned char deleted[] = {0, 1, 2, 3, 4, 1, 5, 6, 7, 8};
    uint64_t id;
    check(isam_record_insert(p, first, &id) == success
        && id == 1, "insert first delete record");
    check(isam_record_insert(p, second, &id) == success
        && id == 2, "insert second delete record");

    size_t writes = fixture.writes;
    const uint64_t absent[] = {0, 3, UINT64_MAX};
    for (size_t i = 0; i < sizeof absent / sizeof absent[0]; i++) {
        result = isam_record_delete(p, absent[i]);
        check(result == failure && errno == ENOENT, "delete absent ID");
    }
    fixture.size_error = EACCES;
    result = isam_record_delete(p, 1);
    check(result == failure && errno == EACCES, "delete size failure");
    fixture.size_error = 0;
    fixture.size_fd = p->dat_fd;
    fixture.fake_size = ISAM_DAT_PREFIX_LEN + 9;
    result = isam_record_delete(p, 1);
    check(result == failure && errno == EIO, "delete invalid geometry");
    fixture.fake_size = 0;
    fixture.read_error = EACCES;
    result = isam_record_delete(p, 1);
    check(result == failure && errno == EACCES, "delete state read failure");
    fixture.read_error = 0;
    int fd = open(path, O_RDWR);
    check(fd >= 0, "open raw delete file");
    const unsigned char invalid = 255;
    check(pwrite(fd, &invalid, 1, ISAM_DAT_PREFIX_LEN) == 1, "corrupt delete state");
    result = isam_record_delete(p, 1);
    check(result == failure && errno == EIO, "delete invalid state");
    const unsigned char live = 1;
    check(pwrite(fd, &live, 1, ISAM_DAT_PREFIX_LEN) == 1, "restore live state");
    check(close(fd) == 0, "close raw delete file");
    check(fixture.writes == writes, "invalid delete must not write");
    check_slot_bytes(path, original, sizeof original);

    fixture.budget = 0;
    result = isam_record_delete(p, 1);
    check(result == failure && errno == ENOSPC, "delete before progress");
    check_slot_bytes(path, original, sizeof original);
    reopen_unchanged(p);

    fixture.budget = SIZE_MAX;
    fixture.max_write = 1;
    writes = fixture.writes;
    check(isam_record_delete(p, 1) == success, "delete with short writes");
    check(fixture.writes > writes + 5, "delete also persists free list");
    check_slot_bytes(path, deleted, sizeof deleted);
    check(isam_check(env, path) == success, "checker accepts deleted slot");

    writes = fixture.writes;
    check_get_error(p, 1, ENOENT);
    result = isam_record_update(p, 1, first);
    check(result == failure && errno == ENOENT, "update deleted record");
    result = isam_record_delete(p, 1);
    check(result == failure && errno == ENOENT, "delete deleted record");
    check(fixture.writes == writes, "deleted record must not be written");
    check(isam_file_unbind(p) == success, "close after delete");
    check(isam_file_bind(p, env, "data") == success, "reopen after delete");
    check_get_error(p, 1, ENOENT);
    unsigned char dest[4];
    check(isam_record_get(p, 2, dest) == success
        && memcmp(dest, second, sizeof dest) == 0,
        "delete preserves neighboring record");
    check(isam_record_insert(p, first, &id) == success
        && id == 1, "reuse deleted ID");
    check_slot_bytes(path, original, sizeof original);

    check(isam_file_unbind(p) == success, "close delete file");
    isam_schema_free(schema);
    check(unlink(path) == 0, "remove delete file");
    remove_index(directory);

    /* Check every byte across two page boundaries. */
    unsigned char large[8193];
    memset(large, 0xa5, sizeof large);
    schema = isam_schema_new(sizeof large, sizeof large);
    check(schema != NULL, "allocate large record schema");
    check(build_and_close(env, "data", schema) == success,
        "create large delete file");
    check(isam_file_bind(p, env, "data") == success, "open large delete file");
    fixture.max_write = SIZE_MAX;
    check(isam_record_insert(p, large, &id) == success
        && id == 1, "insert large record");
    check(isam_record_delete(p, id) == success, "delete large record");
    fd = open(path, O_RDWR);
    check(fd >= 0, "open raw large delete file");
    check(pread(fd, large, sizeof large, ISAM_DAT_PREFIX_LEN + 1) == (ssize_t)sizeof large,
        "read large deleted payload");
    for (size_t i = 0; i < sizeof large; i++)
        check(large[i] == 0xa5, "delete changed large payload");

    check(isam_check(env, path) == success, "check large deleted record");
    const unsigned char tail = 0x77;
    check(pwrite(fd, &tail, 1, ISAM_DAT_PREFIX_LEN + sizeof large) == 1,
        "change deleted payload tail");
    check(isam_check(env, path) == success, "ignore arbitrary deleted bytes");
    memset(large, 0x5a, sizeof large);
    check(isam_record_insert(p, large, &id) && id == 1,
        "reuse large deleted slot");
    memset(large, 0, sizeof large);
    check(isam_record_get(p, id, large) == success,
        "read large replacement");
    for (size_t i = 0; i < sizeof large; i++)
        check(large[i] == 0x5a, "incomplete replacement");

    check(close(fd) == 0, "close raw large delete file");
    check(isam_file_unbind(p) == success, "close large delete file");
    isam_file_free(p);
    check(isam_env_unbind(env) == success, "close delete env");
    isam_env_free(env);
    isam_schema_free(schema);
    check(unlink(path) == 0, "remove large delete file");
    remove_index(directory);
    check(rmdir(directory) == 0, "remove delete directory");
    puts("ISAM fixed-length record deletion and failure handling: OK");
}

struct persistence_record {
    uint32_t user_id;
    uint32_t flags;
    char name[24];
};

_Static_assert(sizeof(struct persistence_record) == 32,
    "persistence test requires a padding-free record");

static const struct persistence_record persistence_records[] = {
    {17, UINT32_C(0x12345678), "Ada"},
    {42, UINT32_C(0x87654321), "Grace"}
};

static void persistence_write(const char *directory)
{
    assert(directory != NULL);
    assert(*directory != '\0');

    struct isam_env *env = isam_env_new();
    struct isam_file *p = isam_file_new();
    struct isam_schema *schema =
        isam_schema_new(sizeof(struct persistence_record),
            sizeof(struct persistence_record));
    check(env != NULL && p != NULL && schema != NULL,
        "allocate persistence writer objects");
    check(isam_env_bind(env, directory) == success, "open writer env");
    check(build_and_close(env, "data", schema) == success,
        "create persistence file");
    isam_schema_free(schema);
    check(isam_file_bind(p, env, "data") == success,
        "open persistence writer file");

    for (size_t i = 0; i < sizeof persistence_records /
        sizeof persistence_records[0]; i++) {
        uint64_t id;
        check(isam_record_insert(p, &persistence_records[i], &id)
            == success && id == i + 1,
            "insert persisted struct");
    }

    check(isam_record_delete(p, 2) == success, "delete before process exit");
    check(isam_file_unbind(p) == success, "close writer file");
    isam_file_free(p);
    check(isam_env_unbind(env) == success, "close writer env");
    isam_env_free(env);
}

static void persistence_read(const char *directory)
{
    assert(directory != NULL);
    assert(*directory != '\0');

    struct isam_env *env = isam_env_new();
    struct isam_file *p = isam_file_new();
    check(env != NULL && p != NULL, "allocate persistence reader objects");
    check(isam_env_bind(env, directory) == success, "open reader env");
    check(isam_file_bind(p, env, "data") == success,
        "open persistence reader file");
    uint64_t id;
    check(isam_unique_id(p, &id) && id == 17, "skip block after abrupt exit");
    uint64_t reused;
    check(isam_record_insert(p, &persistence_records[1], &reused) && reused == 2,
        "reuse after writer process exit");

    for (size_t i = sizeof persistence_records /
        sizeof persistence_records[0]; i > 0; i--) {
        struct persistence_record dest;
        memset(&dest, 0xaa, sizeof dest);
        check(isam_record_get(p, i, &dest) == success, "read persisted struct");
        check(memcmp(&dest, &persistence_records[i - 1], sizeof dest) == 0,
            "persisted struct bytes differ");
    }

    check(isam_file_unbind(p) == success, "close reader file");
    isam_file_free(p);
    check(isam_env_unbind(env) == success, "close reader env");
    isam_env_free(env);
}

static void run_persistence_process(const char *program, const char *mode,
    const char *directory)
{
    assert(program != NULL && *program != '\0');
    assert(mode != NULL && *mode != '\0');
    assert(directory != NULL && *directory != '\0');

    pid_t pid = fork();
    check(pid >= 0, "fork persistence process");
    if (pid == 0) {
        execlp(program, program, mode, directory, (char *)NULL);
        perror("exec persistence process");
        _exit(127);
    }

    int status;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited == -1 && errno == EINTR);

    check(waited == pid, "wait for persistence process");
    check(WIFEXITED(status) && WEXITSTATUS(status) == EXIT_SUCCESS,
        "persistence process failed");
}

static void check_persistence(const char *program)
{
    assert(program != NULL && *program != '\0');

    char directory[] = "./isam-persist-XXXXXX";
    check(mkdtemp(directory) != NULL, "create persistence directory");
    char path[sizeof directory + sizeof "/data.dat"];
    int n = snprintf(path, sizeof path, "%s/data.dat", directory);
    check(n > 0 && (size_t)n < sizeof path, "persistence file path");

    run_persistence_process(program, "--persist-write", directory);
    run_persistence_process(program, "--id-exit", directory);
    /* The writer has exited. The reader starts with a fresh image. */
    run_persistence_process(program, "--persist-read", directory);

    struct stat st;
    check(stat(path, &st) == 0 && st.st_size == 32768 + 66,
        "persisted file size");
    check(unlink(path) == 0, "remove persistence file");
    remove_index(directory);
    check(rmdir(directory) == 0, "remove persistence directory");
    puts("ISAM persistence across independent processes: OK");
}

static void check_dat_case(struct isam_env *env, int fd, const char *path,
    const unsigned char *bytes, size_t len, int expected)
{
    assert(env != NULL && fd >= 0);
    assert(path != NULL && *path != '\0');
    assert(bytes != NULL);
    assert(len > 0 && len <= 32778);

    check(pwrite(fd, bytes, len, 0) == (ssize_t)len, "write checker fixture");
    check(ftruncate(fd, (off_t)len) == 0, "size checker fixture");
    status_t result = isam_check(env, path);
    check(expected == 0 ? result == success :
        result == failure && errno == expected, "checker result");

    struct stat st;
    check(fstat(fd, &st) == 0 && st.st_size == (off_t)len,
        "checker changed file size");
    unsigned char actual[32778];
    check(pread(fd, actual, len, 0) == (ssize_t)len, "read checked file");
    check(memcmp(actual, bytes, len) == 0, "checker modified bytes");
}

static status_t checker_open(void *context, const char *path,
    enum isam_io_open_mode mode, int *out_fd)
{
    assert(context != NULL);
    assert(path != NULL && *path != '\0');
    assert(out_fd != NULL);

    (void)context;
    check(mode == ISAM_IO_OPEN_READONLY, "checker requested writable file");
    if (!isam_io_open(isam_io_posix_ops(), path, mode, out_fd))
        return failure;

    int flags = fcntl(*out_fd, F_GETFL);
    check(flags >= 0 && (flags & O_ACCMODE) == O_RDONLY,
        "checker backend opened writable descriptor");
    return success;
}

static void check_pair_io(const char *base)
{
    assert(base != NULL && *base != '\0');

    struct get_fixture fixture = {
        .budget = SIZE_MAX, .max_read = 37, .interrupts = 2
    };
    const struct isam_io_ops *posix = isam_io_posix_ops();
    struct isam_io_ops ops = {
        .context = &fixture,
        .open = checker_open,
        .close = posix->close,
        .read_at = get_fixture_read,
        .get_size = get_fixture_size
    };
    struct isam_check_error e;
    check(isam_check_pair(&ops, base, &e) && fixture.interrupts == 0,
        "paired check with read-only ops, short reads and EINTR");
    const size_t budgets[] = {0, 127, 128, 129, 26751, 26752, 32767,
        32768, 32769, 36864, 40960, 45056, 45058};
    fixture.read_error = EACCES;
    ops.close = fail_file_close;
    for (size_t i = 0; i < sizeof budgets / sizeof budgets[0]; i++) {
        fixture.budget = budgets[i];
        check(!isam_check_pair(&ops, base, &e) && errno == EACCES,
            "paired read error survives failed closes");
    }

    fixture.budget = SIZE_MAX;
    check(!isam_check_pair(&ops, base, &e) && errno == EIO &&
        strcmp(e.reason, "close") == 0, "paired close error");
    size_t closed = 0;
    ops = *posix;
    ops.context = &closed;
    ops.open = checker_open;
    ops.close = fail_second_close;
    check(!isam_check_pair(&ops, base, &e) && errno == ENOSPC &&
        closed == 2 && !strcmp(e.suffix, ".dat") && !strcmp(e.reason, "close"),
        "report data close error after successful index close");
    puts("ISAM paired checker read and close failures: OK");
}

static void check_checker_io(const char *path)
{
    assert(path != NULL && *path != '\0');

    struct get_fixture fixture = {
        .budget = 32770,
        .max_read = 17,
        .interrupts = 2
    };
    const struct isam_io_ops *posix = isam_io_posix_ops();
    struct isam_io_ops ops = {
        .context = &fixture,
        .open = checker_open,
        .close = posix->close,
        .read_at = get_fixture_read,
        .get_size = get_fixture_size
    };
    check(isam_check_io(&ops, path) == success && fixture.budget == 0 &&
        fixture.interrupts == 0, "checker handles short reads and EINTR");
    fixture.budget = SIZE_MAX;
    fixture.size_error = EACCES;
    status_t result = isam_check_io(&ops, path);
    check(result == failure && errno == EACCES, "checker size failure");
    fixture.size_error = 0;
    fixture.budget = 0;
    fixture.read_error = EACCES;
    result = isam_check_io(&ops, path);
    check(result == failure && errno == EACCES, "checker header read error");
    fixture.budget = 32768;
    result = isam_check_io(&ops, path);
    check(result == failure && errno == EACCES, "checker slot read error");
    fixture.budget = 32769;
    result = isam_check_io(&ops, path);
    check(result == failure && errno == EACCES, "checker second state read error");
    fixture.budget = 32769;
    fixture.read_error = 0;
    result = isam_check_io(&ops, path);
    check(result == failure && errno == EIO, "checker unexpected EOF");

    fixture.budget = SIZE_MAX;
    ops.close = fail_file_close;
    result = isam_check_io(&ops, path);
    check(result == failure && errno == EIO, "checker close failure");
    fixture.size_error = EACCES;
    result = isam_check_io(&ops, path);
    check(result == failure && errno == EACCES,
        "checker preserves original error on failed close");
}

static void check_data_file(void)
{
    struct isam_env *env = isam_env_new();
    check(env != NULL, "checker environment");
    char path[] = "./isam-check-XXXXXX";
    int fd = mkstemp(path);
    check(fd >= 0, "create checker file");
    static const unsigned char valid[32778] = {
        'H', 'I', 'S', 'A', 'M', 'D', 'A', 'T',
        [8] = 3, [12] = 128, [16] = 1, [24] = 4, [32] = 4,
        [32768] = 1, 0xde, 0xad, 0xbe, 0xef,
        1, 0x11, 0x22, 0x33, 0x44
    };
    check_dat_case(env, fd, path, valid, 32768, 0);
    check_dat_case(env, fd, path, valid, 32773, 0);
    check_dat_case(env, fd, path, valid, sizeof valid, 0);
    check_dat_case(env, fd, path, valid, 127, EIO);
    check_dat_case(env, fd, path, valid, 128, EIO);
    check_dat_case(env, fd, path, valid, 32763, EIO);
    check_dat_case(env, fd, path, valid, 32767, EIO);
    check_dat_case(env, fd, path, valid, 32769, EIO);
    check_dat_case(env, fd, path, valid, 32777, EIO);

    const struct {
        size_t offset;
        unsigned char value;
        int error;
    } bad[] = {
        {0, 'X', EINVAL}, {8, 1, ENOTSUP}, {16, 2, ENOTSUP},
        {12, 127, EIO}, {20, 1, EIO}, {127, 1, EIO},
        {24, 0, EIO}, {32, 5, EIO},
        {8, 2, ENOTSUP}, {128, 1, EIO}, {26751, 1, EIO},
        {26752, 1, EIO}, {32767, 1, EIO},
        {32768, 0, 0}, {32768, 2, EIO}, {32773, 0, 0}, {32773, 255, EIO}
    };
    unsigned char bytes[sizeof valid];
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        memcpy(bytes, valid, sizeof bytes);
        bytes[bad[i].offset] = bad[i].value;
        check_dat_case(env, fd, path, bytes, sizeof bytes, bad[i].error);
    }

    /* Payloads are opaque. A changed payload is not detectable. */
    memcpy(bytes, valid, sizeof bytes);
    bytes[32769] = 42;
    check_dat_case(env, fd, path, bytes, sizeof bytes, 0);
    check_dat_case(env, fd, path, valid, sizeof valid, 0);

    memcpy(bytes, valid, sizeof bytes);
    memset(bytes + 32768, 0, 5);
    check_dat_case(env, fd, path, bytes, sizeof bytes, 0);

    check(fchmod(fd, 0400) == 0, "make checker file read-only");
    check(isam_check(env, path) == success, "check read-only file");
    check_checker_io(path);
    check(close(fd) == 0, "close checker fixture");
    check(unlink(path) == 0, "remove checker file");
    check(mkfifo(path, 0600) == 0, "create nonregular checker fixture");
    status_t result = isam_check(env, path);
    check(result == failure && errno == EINVAL, "reject FIFO");
    check(unlink(path) == 0, "remove checker FIFO");
    result = isam_check(env, ".");
    check(result == failure && errno == EINVAL, "reject directory");
    isam_env_free(env);
    puts("ISAM read-only data file consistency check: OK");
}

static void check_idx_pages(void)
{
    char dir[] = "./isam-pages-XXXXXX";
    check(mkdtemp(dir) != NULL, "create page directory");
    char path[sizeof dir + sizeof "/test.idx"];
    int len = snprintf(path, sizeof path, "%s/test.idx", dir);
    check(len > 0 && (size_t)len < sizeof path, "page fixture path");

    const struct isam_io_ops *ops = isam_io_posix_ops();
    int fd;
    struct isam_idx_header header;
    uint64_t npages;
    check(isam_idx_create(ops, path, 4) &&
        isam_idx_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd,
            &header, &npages), "create page fixture");

    uint64_t id = 0;
    for (uint64_t i = 3; i <= 513; i++)
        check(isam_idx_page_alloc(ops, fd, &id) && id == i,
            "append consecutive index page");

    enum { page = 4096 };
    unsigned char buf[page];
    memset(buf, 0xab, sizeof buf);
    check(isam_io_write_exact(ops, fd, 3 * page, buf, sizeof buf) == success,
        "seed old index contents");
    check(!isam_idx_page_release(ops, fd, 514) && errno == EIO,
        "reject release beyond EOF");
    for (uint64_t i = 3; i <= 512; i++)
        check(isam_idx_page_release(ops, fd, i) == success, "release index page");

    const unsigned char marker[page] = {2};
    unsigned char full[page];
    check(isam_io_read_exact(ops, fd, 2 * page, full, page) &&
        full[0] == 1 && full[4] == 254 && full[5] == 1 &&
        full[16] == 3 && full[4088] == 0 && full[4089] == 2,
        "full list count and endpoint IDs");
    check(isam_idx_page_release(ops, fd, 513) == success, "overflow into incoming page");
    const uint64_t unavailable[] = {1, 2, 3, 513};
    for (size_t i = 0; i < sizeof unavailable / sizeof unavailable[0]; i++)
        check(!isam_idx_page_release(ops, fd, unavailable[i]) && errno == EIO,
            "reject reserved or already free page");

    check(isam_io_close(ops, fd) &&
        isam_idx_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd,
            &header, &npages) && npages == 514, "reopen chained page list");

    const unsigned char head[page] = {1, [8] = 1, 2};
    const unsigned char zero[page] = {0};
    check(isam_io_read_exact(ops, fd, 2 * page, buf, page) &&
        !memcmp(buf, head, page), "empty top with a successor");
    check(isam_io_read_exact(ops, fd, 3 * page, buf, page) &&
        !memcmp(buf, marker, page), "scrub listed page");
    check(isam_io_read_exact(ops, fd, 513 * page, buf, page) &&
        !memcmp(buf, full, page), "copy full group unchanged");

    const struct {
        off_t offset;
        unsigned char value;
    } bad[] = {
        {2 * page, 2}, {2 * page + 5, 2}, {2 * page + 16, 1},
        {2 * page + 9, 0}, {513 * page + 4, 0}, {513 * page + 8, 1}
    };
    id = 999;
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        unsigned char saved;
        off_t pos = bad[i].offset;
        check(isam_io_read_exact(ops, fd, pos, &saved, 1) &&
            isam_io_write_exact(ops, fd, pos, &bad[i].value, 1),
            "damage list fixture");
        check(!isam_idx_page_alloc(ops, fd, &id) && errno == EIO &&
            id == 999, "reject corrupt list without returning ID");
        check(isam_io_write_exact(ops, fd, pos, &saved, 1) == success,
            "restore list fixture");
    }

    struct insert_fixture fixture = { .max_write = 37 };
    struct isam_io_ops injected = *ops;
    injected.context = &fixture;
    injected.write_at = insert_fixture_write;
    check(!isam_idx_page_alloc(&injected, fd, &id) && errno == ENOSPC &&
        id == 999, "failed promotion preserves ID");
    fixture.budget = SIZE_MAX;
    check(isam_idx_page_alloc(&injected, fd, &id) && id == 513 &&
        fixture.writes > 3, "reuse list block with short writes");
    check(isam_io_read_exact(ops, fd, 513 * page, buf, sizeof buf) &&
        memcmp(buf, zero, sizeof buf) == 0, "clear former list block");

    check(isam_io_read_exact(ops, fd, 2 * page, buf, page) &&
        !memcmp(buf, full, page), "promote full group unchanged");
    const size_t fields[] = {0, 4, 8, page - 1};
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
        off_t pos = 512 * page + (off_t)fields[i];
        unsigned char saved;
        check(isam_io_read_exact(ops, fd, pos, &saved, 1) == success, "read marker");
        unsigned char changed = saved ^ 1;
        size_t prior = fixture.writes;
        check(isam_io_write_exact(ops, fd, pos, &changed, 1) &&
            !isam_idx_page_alloc(&injected, fd, &id) && errno == EIO &&
            id == 513 && fixture.writes == prior, "reject marker before write");
        check(isam_io_write_exact(ops, fd, pos, &saved, 1) == success, "restore marker");
    }

    for (uint64_t i = 512; i >= 3; i--) {
        check(isam_idx_page_alloc(ops, fd, &id) && id == i,
            "reuse each page once");
        check(isam_io_read_exact(ops, fd, (off_t)i * page, buf, sizeof buf) &&
            memcmp(buf, zero, sizeof buf) == 0, "reused page zeroed");
    }

    check(isam_idx_read_metadata(ops, fd, &header, &npages) &&
        npages == 514, "no growth on reuse");
    check(isam_idx_page_alloc(ops, fd, &id) && id == 514,
        "grow after list exhausted");
    injected.read_at = fail_header_read;
    check(!isam_idx_page_alloc(&injected, fd, &id) && errno == EIO &&
        id == 514, "failed allocator read");
    injected.read_at = ops->read_at;
    injected.get_size = insert_fixture_size;
    fixture.size_fd = fd;
    fixture.fake_size = INT64_MAX - (page - 1);
    size_t writes = fixture.writes;
    check(!isam_idx_page_alloc(&injected, fd, &id) && errno == EOVERFLOW &&
        id == 514 && writes == fixture.writes, "append overflow before write");
    fixture.fake_size = 0;
    check(isam_idx_page_release(ops, fd, 513) == success, "rebuild list after exhaustion");
    fixture.budget = page;
    check(!isam_idx_page_alloc(&injected, fd, &id) && errno == ENOSPC &&
        id == 514, "failed clear after pop preserves output");
    check(isam_io_read_exact(ops, fd, 2 * page, buf, sizeof buf) &&
        buf[4] == 0 && buf[16] == 0, "pop precedes clear");
    check(isam_io_close(ops, fd) && isam_io_unlink(ops, path),
        "discard fixture after failed clear");
    check(isam_idx_create(ops, path, 4) &&
        isam_idx_open(ops, path, ISAM_IO_OPEN_EXISTING, &fd,
            &header, &npages) && isam_idx_page_alloc(ops, fd, &id),
        "fresh fixture for release failure");
    fixture.budget = page;
    check(!isam_idx_page_release(&injected, fd, id) && errno == ENOSPC,
        "release failed after writing marker");
    check(isam_idx_read_metadata(ops, fd, &header, &npages) &&
        isam_io_read_exact(ops, fd, 2 * page, buf, page) && !buf[4],
        "failed publication leaves orphan");
    check(isam_io_close(ops, fd) && isam_io_unlink(ops, path) &&
        rmdir(dir) == 0, "remove page fixture");
    puts("ISAM index page allocation and chained free lists: OK");
}

/* Independent DEF-1 fixture. No production encoder or offset constants. */
static const unsigned char definition[416] = {
    [0] = 2, [4] = 2, [8] = 2,
    [32] = 0x34, [33] = 0x12, [40] = 4, [48] = 3,
    [52] = 0x10, [53] = 1,
    [64] = 0x34, [65] = 0x12, [72] = 1
};

static void check_definition_bytes(void)
{
    unsigned char storage[418];
    unsigned char *buf = storage + 1;
    struct isam_schema *p = isam_schema_new(0x1238, 0x2000);
    check(p != NULL && ISAM_DEF_SIZE == 416, "DEF-1 size");
    memset(storage, 0xa5, sizeof storage);
    check(isam_def_encode(p, 1, buf) && isam_all_zero(buf, 416),
        "unused primary");
    check(isam_def_decode(p, 1, buf) && !isam_schema_get_index(p, 1),
        "empty definition created a primary");

    uint32_t id;
    check(isam_schema_add_index(p, ISAM_INDEX_DUPLICATES, &id) &&
        id == 2, "secondary without primary");
    memset(buf, 0xa5, 416);
    errno = 0;
    check(!isam_def_encode(p, id, buf) && errno == EINVAL,
        "accepted incomplete definition");
    for (size_t i = 0; i < 416; i++)
        check(buf[i] == 0xa5, "failed encode changed output");

    check(isam_schema_add_index_part(p, id, 0x1234, 4,
        ISAM_KEY_SINT | ISAM_KEY_BIG_ENDIAN | ISAM_KEY_DESCENDING) &&
        isam_schema_add_index_part(p, id, 0, 0x1234, ISAM_KEY_BYTES),
        "build fixture");
    check(isam_def_encode(p, id, buf) &&
        memcmp(buf, definition, 416) == 0 &&
        storage[0] == 0xa5 && storage[417] == 0xa5, "DEF-1 bytes");
    isam_schema_free(p);

    p = isam_schema_new(0x1238, 0x2000);
    check(p && isam_def_decode(p, 2, buf), "decode unaligned fixture");
    memset(buf, 0, 416);
    const struct isam_index_def *def = isam_schema_get_index(p, 2);
    check(def && isam_index_def_get_nparts(def) == 2 &&
        isam_index_def_get_flags(def) == ISAM_INDEX_DUPLICATES &&
        isam_index_def_get_key_len(def) == 0x1238, "decoded header");
    const struct isam_key_part *part = isam_index_def_get_part(def, 0);
    check(part->record_offset == 0x1234 && part->part_len == 4 &&
        part->key_type == ISAM_KEY_SINT && part->descending &&
        part->byte_order == ISAM_KEY_BIG_ENDIAN, "decoded integer");
    part = isam_index_def_get_part(def, 1);
    check(!part->record_offset && part->part_len == 0x1234 &&
        part->key_type == ISAM_KEY_BYTES && !part->descending &&
        !part->byte_order, "decoded bytes");
    isam_schema_free(p);
}

static void check_bad_definition(void)
{
    static const struct mutation {
        size_t offset;
        unsigned char value;
    } cases[] = {
        {0, 0}, {0, 1}, {0, 65}, {3, 1}, {4, 0}, {4, 3}, {7, 1},
        {8, 0}, {8, 17}, {11, 1}, {32, 0x35}, {39, 0xff},
        {40, 0}, {40, 3}, {47, 0xff}, {48, 0}, {48, 0x83},
        {51, 1}, {52, 0}, {52, 0x30}, {53, 2}, {64, 0x39},
        {72, 4}, {76, 0x20}, {77, 0xff}
    };
    unsigned char buf[416];
    struct isam_schema *p = isam_schema_new(0x1238, 0x2000);
    check(p != NULL, "allocate corruption fixture");
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        memcpy(buf, definition, sizeof buf);
        buf[cases[i].offset] = cases[i].value;
        errno = 0;
        check(!isam_def_decode(p, 2, buf) && errno == EIO &&
            !isam_schema_get_index(p, 2), "invalid definition field");
    }

    for (size_t i = 0; i < sizeof buf; i++) {
        memset(buf, 0, sizeof buf);
        buf[i] = 1;
        errno = 0;
        check(!isam_def_decode(p, 2, buf) && errno == EIO,
            "dirty empty slot");
        if (i < 12 || (i >= 32 && i < 54) || (i >= 56 && i < 78))
            continue;

        memcpy(buf, definition, sizeof buf);
        buf[i] = 1;
        errno = 0;
        check(!isam_def_decode(p, 2, buf) && errno == EIO,
            "nonzero reserved byte or unused part");
    }

    check(isam_def_decode(p, 2, definition) == success, "retry after corruption");
    isam_schema_free(p);

    /* Each range fits independently. The concatenation cannot fit. */
    p = isam_schema_new(SIZE_MAX, SIZE_MAX);
    check(p != NULL, "allocate overflow fixture");
    memcpy(buf, definition, sizeof buf);
    memset(buf + 32, 0, 24);
    isam_encode_uint(buf + 40, 8, SIZE_MAX);
    buf[48] = ISAM_KEY_BYTES;
    errno = 0;
    check(!isam_def_decode(p, 2, buf) && errno == EIO &&
        !isam_schema_get_index(p, 2), "combined key length overflow");
    buf[8] = 1;
    memset(buf + 56, 0, 24);
    check(isam_def_decode(p, 2, buf) &&
        isam_index_def_get_key_len(isam_schema_get_index(p, 2)) == SIZE_MAX,
        "largest representable key length");
    isam_schema_free(p);
}

static void check_definition_slots(void)
{
    struct isam_schema *p = isam_schema_new(128, 128);
    struct isam_schema *copy = isam_schema_new(128, 128);
    check(p && copy && isam_schema_add_primary(p, ISAM_INDEX_UNIQUE),
        "definition schemas");
    for (uint32_t id = 1; id <= 64; id++) {
        if (id > 1) {
            uint32_t next;
            check(isam_schema_add_index(p, ISAM_INDEX_UNIQUE, &next) &&
                next == id, "allocate definition");
        }

        for (size_t i = 0; i < 16; i++) {
            uint32_t order = i < 8 ? ISAM_KEY_LITTLE_ENDIAN : 0;
            check(isam_schema_add_index_part(p, id, i * 8,
                (size_t)1 << (i % 4), ISAM_KEY_UINT | order) == success,
                "full definition");
        }
    }

    for (uint32_t id = 64; id > 0; id--) {
        unsigned char buf[416], again[416];
        check(isam_def_encode(p, id, buf) && buf[0] == id &&
            buf[4] == 1 && buf[8] == 16 && buf[52] == 0x20 &&
            buf[412] == ISAM_NATIVE_ORDER, "encode full definition");
        check(isam_def_decode(copy, id, buf) &&
            isam_def_encode(copy, id, again) &&
            !memcmp(buf, again, sizeof buf), "definition round trip");
    }

    isam_schema_free(copy);
    isam_schema_free(p);
    puts("ISAM DEF-1 fixtures, corruption and 64 full slots: OK");
}

/* The reader starts after exec and has no creation schema. */
static void read_stored_schema(const char *directory, bool sparse)
{
    assert(directory != NULL && *directory != '\0');

    struct isam_env *env = isam_env_new();
    struct isam_file *file = isam_file_new();
    check(env && file && isam_env_bind_readonly(env, directory) &&
        isam_file_bind(file, env, "data"), "schema reader open");
    const struct isam_schema *schema = isam_file_get_schema(file);
    check(schema && isam_schema_get_min_len(schema) == 8 &&
        isam_schema_get_max_len(schema) == 8, "reopened record bounds");

    for (uint32_t id = 1; id <= 64; id++) {
        const struct isam_index_def *def = isam_schema_get_index(schema, id);
        if (sparse && id != 2 && id != 64) {
            check(def == NULL, "unexpected index in a gap");
            continue;
        }

        check(def != NULL, "missing index after exec");
        if (id == 1) {
            check(isam_index_def_get_flags(def) == ISAM_INDEX_UNIQUE &&
                isam_index_def_get_nparts(def) == 1, "primary definition");
            const struct isam_key_part *part = isam_index_def_get_part(def, 0);
            check(part->key_type == ISAM_KEY_SINT && !part->descending &&
                part->record_offset == 0 && part->part_len == 8 &&
                part->byte_order == ISAM_KEY_LITTLE_ENDIAN, "primary part");
            continue;
        }

        check(isam_index_def_get_flags(def) == ISAM_INDEX_DUPLICATES &&
            isam_index_def_get_nparts(def) == 2, "secondary definition");
        const struct isam_key_part *a = isam_index_def_get_part(def, 0);
        const struct isam_key_part *b = isam_index_def_get_part(def, 1);
        check(a->record_offset == (id - 1) % 8 && a->part_len == 1 &&
            a->key_type == ISAM_KEY_BYTES && !a->descending &&
            a->byte_order == 0, "secondary byte part");
        check(b->record_offset == (id - 1) / 8 && b->part_len == 1 &&
            b->key_type == ISAM_KEY_UINT && b->descending &&
            b->byte_order == ISAM_KEY_BIG_ENDIAN, "secondary integer part");
    }

    check(isam_file_unbind(file) && isam_env_unbind(env), "schema reader close");
    isam_file_free(file);
    isam_env_free(env);
}

/* The sparse fixture defines only indexes 2 and 64. Both keys
 * consist of two zero bytes for the single live, all-zero record.
 */
static void check_roots(const char *base, const char *dat, const char *idx,
    struct isam_env *env)
{
    assert(base != NULL && dat != NULL && idx != NULL && env != NULL);

    const struct isam_io_ops *ops = isam_io_posix_ops();
    int data = open(dat, O_RDWR);
    int fd = open(idx, O_RDWR);
    unsigned char slots[18] = {0};
    struct isam_check_error error;
    check(data >= 0 && fd >= 0 &&
        isam_io_write_exact(ops, data, 32768, slots, sizeof slots) &&
        isam_idx_record_push(ops, fd, 2, 2) &&
        isam_idx_record_push(ops, fd, 2, 1) &&
        isam_check_pair(ops, base, &error), "all deleted, no roots");
    uint64_t id;
    slots[0] = 1;
    check(isam_idx_record_pop(ops, fd, 2, &id) && id == 1 &&
        isam_io_write_exact(ops, data, 32768, slots, 1) && !close(data),
        "make slot 1 live");
    check(!isam_check_pair(ops, base, &error) && errno == EIO,
        "live record without trees");

    /* An independent BTREE-1 leaf with record ID 1. */
    unsigned char leaf[4096] = {4, [4] = 1, [6] = 2, [18] = 1};
    check(isam_idx_page_alloc(ops, fd, &id) && id == 3 &&
        isam_io_write_exact(ops, fd, 12288, leaf, sizeof leaf) &&
        isam_idx_set_root(ops, fd, 2, id), "publish index 2");
    check(isam_idx_page_alloc(ops, fd, &id) && id == 4 &&
        isam_idx_page_release(ops, fd, id), "prepare listed page");
    struct isam_idx_header h;
    uint64_t pages;
    check(isam_idx_read_metadata(ops, fd, &h, &pages) &&
        pages == 5 && h.roots[1] == 3, "page before reuse");
    leaf[6] = 64;
    check(isam_idx_page_alloc(ops, fd, &id) && id == 4 &&
        isam_io_write_exact(ops, fd, 16384, leaf, sizeof leaf),
        "reuse listed page for index 64");

    struct isam_io_ops fault = *ops;
    fault.read_at = fail_header_read;
    check(!isam_idx_set_root(&fault, fd, 64, id) && errno == EIO,
        "root read failure");
    fault = *ops;
    fault.get_size = fail_idx_size;
    check(!isam_idx_set_root(&fault, fd, 64, id) && errno == EACCES,
        "root geometry failure");
    struct insert_fixture writer = { .max_write = 41 };
    fault = *ops;
    fault.context = &writer;
    fault.write_at = insert_fixture_write;

    /* Page 4 is ours. Simulate a shorter file or a conflicting
     * dictionary entry before publishing the initialized leaf. */
    writer.size_fd = fd;
    fault.get_size = insert_fixture_size;
    writer.fake_size = 4 * ISAM_IDX_PAGE_SIZE;
    check(!isam_idx_set_root(&fault, fd, 64, id) && errno == EIO &&
        !writer.writes, "root at EOF");
    writer.fake_size = ISAM_IDX_PAGE_SIZE - 1;
    check(!isam_idx_set_root(&fault, fd, 64, id) && errno == EIO &&
        !writer.writes, "file shrank after dictionary read");
    writer.fake_size = 0;
    check(pwrite(fd, "\004", 1, 48) == 1 &&
        !isam_idx_set_root(&fault, fd, 64, id) && errno == EIO &&
        !writer.writes && pwrite(fd, "\003", 1, 48) == 1,
        "reject conflicting root before dictionary write");
    check(!isam_idx_set_root(&fault, fd, 64, id) && errno == ENOSPC,
        "root write failure");
    writer.budget = 4096;
    check(isam_idx_set_root(&fault, fd, 64, id) && !writer.budget &&
        close(fd) == 0, "publish last root with short writes");
    check(isam_idx_open(ops, idx, ISAM_IO_OPEN_EXISTING, &fd, &h, &pages) &&
        pages == 5 &&
        h.roots[1] == 3 && h.roots[63] == 4 &&
        isam_check_pair(ops, base, &error), "roots after page reuse and reopen");
    check_pair_io(base);
    check_list_damage(base, idx, 544, 5, 0, 0);
    check_list_damage(base, idx, 544, 1, 0, 0);
    check_list_damage(base, idx, 544, 3, 0, 0);
    check_list_damage(base, idx, 544, 0, 0, 0);
    check_list_damage(base, idx, 16384 + 6, 2, 4, 0);
    check_list_damage(base, idx, 12288 + 18, 3, 3, 0);

    check(isam_idx_page_alloc(ops, fd, &id) && id == 5 &&
        !isam_check_pair(ops, base, &error) && errno == EIO &&
        error.page == 5, "orphan after two trees");
    struct isam_file *file = isam_file_new();
    check(file && pwrite(fd, "\005", 1, 40) == 1 &&
        !isam_file_bind(file, env, "data") && errno == EIO &&
        !isam_check_pair(ops, base, &error) && errno == EIO &&
        pwrite(fd, "\000", 1, 40) == 1, "root without definition");
    check(isam_idx_page_release(ops, fd, id) &&
        isam_file_bind(file, env, "data") && isam_file_unbind(file) &&
        isam_check_pair(ops, base, &error), "trees and both lists");
    isam_file_free(file);
    check_list_damage(base, idx, 544, 5, 5, 0);
    check(isam_idx_set_root(ops, fd, 64, 0) &&
        isam_idx_page_release(ops, fd, 4) &&
        isam_idx_read_metadata(ops, fd, &h, &pages) &&
        !h.roots[63] && h.roots[1] == 3 && pages == 6, "detach root before release");
    /* A damaged root refers to a listed page, not the head. */
    check(pwrite(fd, "\004", 1, 544) == 1 &&
        !isam_check_pair(ops, base, &error) && errno == EIO &&
        error.page == 4, "root already owned by the free list");
    id = 999;
    check(!isam_idx_page_alloc(ops, fd, &id) && errno == EIO && id == 999,
        "never allocate a listed root");
    check(pwrite(fd, "\000", 1, 544) == 1, "restore detached root");
    writer.budget = 49;
    check(!isam_idx_set_root(&fault, fd, 2, 0) && errno == ENOSPC &&
        !writer.budget, "partial dictionary write reports failure");
    check(close(fd) == 0, "discard damaged dictionary");
    puts("ISAM persistent roots, allocator reuse and paired tree checks: OK");
}

static void check_deleted_anchor(struct isam_file *file, struct isam_file *other)
{
    assert(file != NULL && other != NULL && file != other);

    struct isam_cursor *a = isam_cursor_open(file, 64);
    struct isam_cursor *b = isam_cursor_open(file, 64);
    struct isam_cursor *pending = isam_cursor_open(file, 64);
    char row[2] = { '?', 'b' };
    uint64_t slot = 0;
    check(a && b && pending &&
        isam_cursor_read(a, row, &slot, ISAM_FIRST) && slot == 1 &&
        isam_cursor_read(b, row, &slot, ISAM_NEXT) == failure && errno == ENODATA,
        "independent cursors before delete");
    row[1] = 'b';
    check(isam_cursor_read(b, row, &slot, ISAM_EQ) && slot == 2 &&
        isam_cursor_start(pending, row, 0, ISAM_EQ), "position on B");
    check(isam_record_delete_key(other, "2a") &&
        !isam_record_delete_key(other, "2b") && errno == ENOENT &&
        !isam_record_get(file, 2, row) && errno == ENOENT,
        "delete B using primary only");
    check(!isam_cursor_read(b, row, &slot, ISAM_CURR) && errno == ENOENT &&
        slot == 2 && isam_cursor_read(b, row, &slot, ISAM_PREV) && slot == 1,
        "missing CURR retains anchor for PREV");
    check(isam_cursor_read(a, row, &slot, ISAM_NEXT) && slot == 3 &&
        isam_cursor_read(pending, row, &slot, ISAM_NEXT) && slot == 3,
        "skip deleted neighbor and pending hit");
    check(isam_record_insert(other, "4b", &slot) && slot == 2 &&
        isam_cursor_read(a, row, &slot, ISAM_PREV) && slot == 2 &&
        isam_cursor_start(pending, row, 0, ISAM_EQ), "reuse B");
    check(isam_record_delete_key(other, "4?") &&
        isam_record_insert(other, "5d", &slot) && slot == 2 &&
        isam_record_insert(other, "6b", &slot) && slot == 4,
        "same secondary in different slot");
    slot = 999;
    check(!isam_cursor_read(a, row, &slot, ISAM_CURR) && errno == ENOENT &&
        slot == 999 && isam_cursor_read(a, row, &slot, ISAM_NEXT) && slot == 3 &&
        isam_cursor_read(pending, row, &slot, ISAM_PREV) && slot == 1,
        "skip replacement in both directions");
    check(isam_cursor_read(a, row, &slot, ISAM_PREV) && slot == 4 &&
        isam_record_delete_key(other, "6?") &&
        isam_record_insert(other, "7b", &slot) && slot == 4 &&
        isam_cursor_read(a, row, &slot, ISAM_CURR) && !memcmp(row, "7b", 2),
        "identical key and slot reuse is visible");
    check(isam_cursor_close(a) && isam_cursor_close(b) &&
        isam_cursor_close(pending), "close delete cursors");
}

static void check_key_update(void)
{
    static const struct isam_table_spec spec = {
        .name = "users", .min_len = 4, .max_len = 4,
        .indexes = {
            [1] = { .flags = ISAM_INDEX_UNIQUE, .parts = {{
                .part_len = 1, .key_type = ISAM_KEY_BYTES
            }}},
            [2] = { .flags = ISAM_INDEX_UNIQUE, .parts = {{
                .record_offset = 1, .part_len = 1, .key_type = ISAM_KEY_BYTES
            }}},
            [64] = { .flags = ISAM_INDEX_UNIQUE, .parts = {{
                .record_offset = 2, .part_len = 1, .key_type = ISAM_KEY_BYTES
            }}}
        }
    };
    char dir[] = "./isam-update-key-XXXXXX", base[128], dat[128], idx[128];
    check(mkdtemp(dir) != NULL, "update directory");
    snprintf(base, sizeof base, "%s/users", dir);
    snprintf(dat, sizeof dat, "%s/users.dat", dir);
    snprintf(idx, sizeof idx, "%s/users.idx", dir);
    struct isam_env *env = isam_env_new();
    struct insert_fixture io = { .max_write = 997 };
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.context = &io;
    ops.read_at = update_fixture_read;
    ops.write_at = insert_fixture_write;
    check(env != NULL, "update environment");
    isam_env_set_io_ops(env, &ops);
    check(isam_env_bind(env, dir) == success, "bind update environment");

    const size_t page = ISAM_IDX_PAGE_SIZE;
    const size_t budgets[] = { SIZE_MAX, 0, 7, page + 7, 2 * page + 7,
        3 * page + 7, 4 * page, 4 * page + 2 };
    for (size_t i = 0; i < sizeof budgets / sizeof budgets[0]; i++) {
        io.budget = SIZE_MAX;
        struct isam_file *file = isam_file_build_from_spec(env, &spec);
        struct isam_file *other = isam_file_open(env, spec.name);
        uint64_t slot;
        char row[4] = { '2', 'b', 'y', '+' };
        check(file && other && isam_record_insert(file, "1ax+", &slot) &&
            isam_record_insert(file, row, &slot) &&
            isam_record_insert(file, "3cz+", &slot), "seed update pair");
        size_t writes = io.writes;
        io.read_error = EACCES;
        check(!isam_record_update_key(file, row) && errno == EACCES,
            "propagate update read error");
        io.read_error = 0;
        check(!isam_record_update_key(file, "4dw-") && errno == ENOENT &&
            !isam_record_update(file, 2, "1dw-") && errno == EINVAL &&
            !isam_record_update_key(file, "2dx-") && errno == EEXIST &&
            io.writes == writes && isam_record_get(other, 2, row) &&
            !memcmp(row, "2by+", 4), "reject before any update write");
        io.budget = budgets[i];
        if (!i) {
            struct isam_cursor *c = isam_cursor_open(other, 2);
            check(c && isam_cursor_read(c, row, &slot, ISAM_EQ) && slot == 2 &&
                isam_record_update(file, slot, "2by-") && io.writes == writes + 1 &&
                isam_cursor_read(c, row, NULL, ISAM_CURR) && row[3] == '-',
                "payload only writes once");
            check(isam_record_update_key(file, "2dw+") &&
                !isam_cursor_read(c, row, NULL, ISAM_CURR) && errno == ENOENT &&
                isam_cursor_read(c, row, &slot, ISAM_NEXT) && slot == 3 &&
                isam_cursor_read(c, row, &slot, ISAM_NEXT) && slot == 2 &&
                !memcmp(row, "2dw+", 4) && isam_cursor_close(c),
                "resume after moving two keys");
            memcpy(row, "2by?", 4);
            check(!isam_record_find(other, 2, row, &slot) && errno == ENOENT &&
                !isam_record_find(other, 64, row, &slot) && errno == ENOENT,
                "old secondary keys removed");
        } else {
            check(!isam_record_update_key(file, "2dw+") && errno == ENOSPC &&
                io.budget == 0 && !isam_record_get(other, 1, row) && errno == EIO &&
                !isam_record_update_key(file, row) && errno == EIO,
                "stop both handles after failed update");
        }

        check(isam_file_close(other) && isam_file_close(file), "close update pair");
        if (!i) {
            struct isam_check_error error;
            file = isam_file_open(env, spec.name);
            memcpy(row, "??w+", 4);
            check(file && isam_record_find(file, 64, row, &slot) && slot == 2 &&
                !memcmp(row, "2dw+", 4) && isam_file_close(file) &&
                isam_check_pair(&ops, base, &error), "reopen moved keys");
        }

        check(!unlink(dat) && !unlink(idx), "discard update fixture");
    }

    check(isam_env_unbind(env) && !rmdir(dir), "close update directory");
    isam_env_free(env);
}

static void check_key_delete(void)
{
    static const struct isam_table_spec spec = {
        .name = "names", .min_len = 2, .max_len = 2,
        .indexes = {
            [1] = { .flags = ISAM_INDEX_UNIQUE, .parts = {{
                .part_len = 1, .key_type = ISAM_KEY_BYTES
            }}},
            [64] = { .flags = ISAM_INDEX_UNIQUE, .parts = {{
                .record_offset = 1, .part_len = 1, .key_type = ISAM_KEY_BYTES
            }}}
        }
    };
    char dir[] = "./isam-delete-key-XXXXXX", base[128], dat[128], idx[128];
    check(mkdtemp(dir) != NULL, "delete directory");
    snprintf(base, sizeof base, "%s/names", dir);
    snprintf(dat, sizeof dat, "%s/names.dat", dir);
    snprintf(idx, sizeof idx, "%s/names.idx", dir);
    struct isam_env *env = isam_env_new();
    struct insert_fixture io = { .max_write = 997 };
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.context = &io;
    ops.read_at = update_fixture_read;
    ops.write_at = insert_fixture_write;
    check(env != NULL, "delete environment");
    isam_env_set_io_ops(env, &ops);
    check(isam_env_bind(env, dir) == success, "bind delete environment");

    /* Each three-entry tree rewrites one leaf before the slot and stack. */
    const size_t page = ISAM_IDX_PAGE_SIZE;
    const size_t budgets[] = { SIZE_MAX, 0, 7, page, page + 7,
        2 * page, 2 * page + 1, 2 * page + 8 };
    for (size_t i = 0; i < sizeof budgets / sizeof budgets[0]; i++) {
        io.budget = SIZE_MAX;
        struct isam_file *file = isam_file_build_from_spec(env, &spec);
        struct isam_file *other = isam_file_open(env, spec.name);
        uint64_t slot;
        check(file && other && isam_record_insert(file, "1a", &slot) &&
            isam_record_insert(file, "2b", &slot) &&
            isam_record_insert(file, "3c", &slot), "seed delete pair");
        size_t writes = io.writes;
        io.read_error = EACCES;
        check(!isam_record_delete_key(file, "2?") && errno == EACCES &&
            io.writes == writes, "preflight failure does not write");
        io.read_error = 0;
        io.budget = budgets[i];
        if (i == 0) {
            check_deleted_anchor(file, other);
        } else {
            check(!isam_record_delete_key(file, "2?") && errno == ENOSPC &&
                io.budget == 0, "original delete error");
            char row[2];
            check(!isam_record_get(other, 1, row) && errno == EIO &&
                !isam_record_delete_key(file, "1?") && errno == EIO &&
                !isam_file_open(env, spec.name) && errno == EIO,
                "stop active pair after failed delete");
        }

        check(isam_file_close(other) && isam_file_close(file), "close delete pair");
        if (i == 0) {
            struct isam_check_error error;
            check(isam_check_pair(&ops, base, &error) == success, "check reuse");
            file = isam_file_open(env, spec.name);
            char row[2] = { '?', 'b' };
            check(file && isam_record_find(file, 64, row, &slot) && slot == 4 &&
                row[0] == '7' && isam_file_close(file), "reopen after reuse");
        }

        check(!unlink(dat) && !unlink(idx), "discard delete fixture");
    }

    check(isam_env_unbind(env) && !rmdir(dir), "close delete directory");
    isam_env_free(env);
}

static void check_vote_insert(void)
{
    static const struct isam_table_spec votes = {
        .name = "votes", .min_len = 3, .max_len = 3,
        .indexes = {
            [1] = { .flags = ISAM_INDEX_UNIQUE, .parts = {
                { .part_len = 1, .key_type = ISAM_KEY_UINT },
                { .record_offset = 1, .part_len = 1, .key_type = ISAM_KEY_UINT }
            }},
            [2] = { .flags = ISAM_INDEX_UNIQUE, .parts = {
                { .record_offset = 1, .part_len = 1, .key_type = ISAM_KEY_UINT },
                { .part_len = 1, .key_type = ISAM_KEY_UINT }
            }}
        }
    };
    char dir[] = "./isam-votes-XXXXXX";
    char base[128], dat[128], idx[128];
    check(mkdtemp(dir) != NULL, "votes directory");
    snprintf(base, sizeof base, "%s/votes", dir);
    snprintf(dat, sizeof dat, "%s/votes.dat", dir);
    snprintf(idx, sizeof idx, "%s/votes.idx", dir);
    struct isam_env *env = isam_env_open(dir);
    check(env != NULL, "votes environment");
    struct isam_file *file = isam_file_build_from_spec(env, &votes);
    uint64_t slot;
    check(file && isam_record_insert(file, "ab+", &slot) &&
        isam_record_insert(file, "ac+", &slot) &&
        isam_record_insert(file, "cb-", &slot) && slot == 3,
        "allow repeated parts in distinct pairs");
    check(!isam_record_insert(file, "ab-", &slot) && errno == EEXIST &&
        slot == 3, "one vote per user and post");
    char vote[3] = {'a', 'c', '?'};
    check(isam_record_find(file, 2, vote, &slot) && slot == 2 &&
        !memcmp(vote, "ac+", 3), "reverse composite lookup");
    vote[1] = 'b';
    check(isam_record_find(file, 1, vote, &slot) && slot == 1 &&
        !memcmp(vote, "ab+", 3), "composite primary lookup");
    vote[0] = 'c';
    vote[1] = 'c';
    check(!isam_record_find(file, 1, vote, &slot) && errno == ENOENT &&
        slot == 1 && !memcmp(vote, "cc+", 3), "missing composite pair");
    check(!isam_record_delete(file, 1) && errno == ENOTSUP,
        "keep indexed slot delete disabled");
    check(!isam_record_update(file, 1, "ax-") && errno == EINVAL &&
        isam_record_update_key(file, "ab-") && isam_record_get(file, 1, vote) &&
        !memcmp(vote, "ab-", 3), "keep composite primary stable");
    check(isam_record_delete_key(file, "ab?") &&
        !isam_record_delete_key(file, "ab+") && errno == ENOENT,
        "delete by composite primary ignores payload");
    memcpy(vote, "ab?", 3);
    check(!isam_record_find(file, 2, vote, &slot) && errno == ENOENT &&
        isam_record_get(file, 2, vote) && !memcmp(vote, "ac+", 3),
        "remove only the matching vote");
    struct isam_check_error error;
    check(isam_file_close(file) && isam_check_pair(isam_io_posix_ops(), base,
        &error) && !unlink(dat) && !unlink(idx), "verify both vote orders");

    struct isam_table_spec secondary = votes;
    secondary.indexes[1] = (struct isam_index_spec){0};
    file = isam_file_build_from_spec(env, &secondary);
    check(file && !isam_record_update_key(file, "ab+") && errno == EINVAL,
        "update needs a primary");
    check(file && !isam_record_delete_key(file, "ab+") && errno == EINVAL,
        "delete needs a primary");
    check(file && isam_record_insert(file, "ab+", &slot) &&
        !isam_record_insert(file, "ab-", &slot) && errno == EEXIST &&
        isam_file_close(file) && isam_check_pair(isam_io_posix_ops(), base,
        &error) && !unlink(dat) && !unlink(idx), "unique secondary alone");

    struct isam_table_spec wide = votes;
    wide.min_len = wide.max_len = 241;
    wide.indexes[2].parts[0].part_len = 240;
    wide.indexes[2].parts[0].key_type = ISAM_KEY_BYTES;
    unsigned char record[241] = {0};
    file = isam_file_build_from_spec(env, &wide);
    check(file && !isam_record_delete_key(file, record) && errno == E2BIG,
        "wide delete");
    slot = 999;
    check(file && !isam_record_find(file, 2, record, &slot) &&
        errno == E2BIG && slot == 999, "wide lookup");
    check(file && !isam_record_insert(file, record, &slot) &&
        errno == E2BIG && slot == 999 && isam_file_close(file) &&
        isam_check_pair(isam_io_posix_ops(), base, &error) &&
        !unlink(dat) && !unlink(idx), "reject wide final key before writing");
    check(isam_env_close(env) && !rmdir(dir), "remove votes directory");
}

static void check_unique_insert(void)
{
    struct user {
        uint64_t id;
        char name[32];
    };
    static const struct isam_table_spec users = {
        .name = "users", .min_len = sizeof(struct user),
        .max_len = sizeof(struct user),
        .indexes = {
            [1] = { .flags = ISAM_INDEX_UNIQUE, .parts = {{
                .part_len = sizeof(uint64_t), .key_type = ISAM_KEY_UINT
            }}},
            [64] = { .flags = ISAM_INDEX_UNIQUE, .parts = {{
                .record_offset = offsetof(struct user, name),
                .part_len = 32, .key_type = ISAM_KEY_BYTES, .descending = true
            }}}
        }
    };
    char dir[] = "./isam-users-XXXXXX";
    char base[128], dat[128], idx[128];
    check(mkdtemp(dir) != NULL, "users directory");
    snprintf(base, sizeof base, "%s/users", dir);
    snprintf(dat, sizeof dat, "%s/users.dat", dir);
    snprintf(idx, sizeof idx, "%s/users.idx", dir);
    struct insert_fixture fixture = { .budget = SIZE_MAX, .max_write = 997 };
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.read_at = update_fixture_read;
    ops.write_at = insert_fixture_write;
    ops.context = &fixture;
    struct isam_env *env = isam_env_new();
    check(env != NULL, "users environment");
    isam_env_set_io_ops(env, &ops);
    check(isam_env_bind(env, dir) == success, "open users directory");
    struct isam_table_spec bad = users;
    bad.indexes[1].flags = ISAM_INDEX_DUPLICATES;
    check(!isam_file_build_from_spec(env, &bad) && errno == EINVAL,
        "primary must be unique");
    struct isam_file *file = isam_file_build_from_spec(env, &users);
    check(file != NULL, "build users");
    struct isam_file *other = isam_file_open(env, "users");
    check(other != NULL, "second users handle");
    struct user probe = { .name = "boa" };
    uint64_t unchanged = 99;
    check(!isam_record_find(file, 64, &probe, &unchanged) && errno == ENOENT &&
        unchanged == 99 && !strcmp(probe.name, "boa"), "empty tree");
    check(!isam_record_find(file, 2, &probe, &unchanged) && errno == EINVAL &&
        unchanged == 99, "undefined index");
    check(!isam_cursor_open(file, 2) && errno == EINVAL, "undefined cursor");
    struct isam_cursor *by_id = isam_cursor_open(file, 1);
    struct isam_cursor *by_name = isam_cursor_open(file, 64);
    check(by_id && by_name && !isam_file_close(file) && errno == EBUSY,
        "two indexed cursors borrow handle");
    check(!isam_cursor_read(by_id, &probe, &unchanged, ISAM_LAST) &&
        errno == ENOENT && unchanged == 99, "empty indexed last");
    check(!isam_cursor_start(by_name, NULL, 0, ISAM_FIRST) && errno == ENOENT,
        "empty indexed start");
    const struct user rows[] = {
        {1, "boa"}, {2, "ola"}, {1, "per"}, {3, "boa"}, {1, "ola"}, {3, "per"}
    };
    uint64_t slot;
    struct user row;
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        slot = 999;
        size_t writes = fixture.writes;
        if (i >= 2 && i <= 4) {
            check(!isam_record_insert(other, &rows[i], &slot) &&
                errno == EEXIST && slot == 999 && fixture.writes == writes,
                "unique collision must not write or publish a slot");
        } else {
            check(isam_record_insert(file, &rows[i], &slot) &&
                slot == rows[i].id && isam_record_get(other, slot, &row) &&
                row.id == rows[i].id && !strcmp(row.name, rows[i].name),
                "read inserted user on other handle");
        }
    }

    size_t before = fixture.writes;
    fixture.read_error = EACCES;
    slot = 777;
    check(!isam_record_insert(file, &rows[0], &slot) && errno == EACCES &&
        slot == 777 && fixture.writes == before, "preflight read failure");
    fixture.read_error = 0;

    check(isam_cursor_start(by_id, NULL, 0, ISAM_LAST) &&
        isam_cursor_read(by_id, &row, &slot, ISAM_PREV) && row.id == 3 &&
        isam_cursor_read(by_id, &row, &slot, ISAM_PREV) && row.id == 2,
        "indexed pending last and reverse");
    row = (struct user){ .name = "oz" };
    fixture.reject_size = sizeof row;
    check(isam_cursor_start(by_name, &row, 32, ISAM_GE) && !strcmp(row.name, "oz"),
        "descending GE selects ola without payload");
    fixture.reject_size = 0;
    check(!isam_cursor_start(by_name, &row, 33, ISAM_GT) && errno == EINVAL,
        "excessive length preserves pending hit");
    for (uint64_t i = 4; i <= 620; i++) {
        row = (struct user){ .id = 1000 - i };
        snprintf(row.name, sizeof row.name, "user-%04u", (unsigned)i);
        check(isam_record_insert(i % 2 ? file : other, &row, &slot) && slot == i,
            "grow both trees through separate handles");
    }

    /* Move a descending run across leaf boundaries and back. */
    for (uint64_t i = 4; i <= 620; i++) {
        row = (struct user){ .id = 1000 - i };
        snprintf(row.name, sizeof row.name, "alias-%04u", (unsigned)i);
        check(isam_record_update_key(other, &row) &&
            isam_record_find(file, 64, &row, &slot) && slot == i &&
            row.id == 1000 - i, "move secondary across leaves");
    }

    for (uint64_t i = 620; i >= 4; i--) {
        row = (struct user){ .id = 1000 - i };
        snprintf(row.name, sizeof row.name, "user-%04u", (unsigned)i);
        check(isam_record_update(file, i, &row) &&
            isam_record_find(other, 64, &row, &slot) && slot == i,
            "restore secondary by slot");
    }

    size_t writes_before = fixture.writes;
    slot = 999;
    fixture.read_error = EACCES;
    check(!isam_cursor_read(by_name, &row, &slot, ISAM_NEXT) &&
        errno == EACCES && slot == 999, "pending tree failure");
    fixture.read_error = 0;
    fixture.reject_size = sizeof row;
    check(!isam_cursor_read(by_name, &row, &slot, ISAM_NEXT) &&
        errno == EACCES && slot == 999, "pending payload failure");
    fixture.reject_size = 0;
    check(isam_cursor_read(by_name, &row, &slot, ISAM_NEXT) && slot == 2 &&
        !strcmp(row.name, "ola") && isam_cursor_read(by_name, &row, NULL, ISAM_NEXT)
        && !strcmp(row.name, "boa"), "retry pending actual match across splits");
    check(isam_cursor_read(by_id, &row, &slot, ISAM_CURR) && row.id == 2 &&
        isam_cursor_read(by_id, &row, &slot, ISAM_NEXT) && row.id == 3,
        "independent primary position after root split");
    check(isam_cursor_read(by_id, &row, &slot, ISAM_NEXT) && row.id == 380 &&
        slot == 620, "new successor inserted by other handle");
    fixture.read_error = ENOENT;
    check(!isam_cursor_read(by_id, &row, &slot, ISAM_NEXT) && errno == ENOENT &&
        slot == 620, "backend ENOENT is not exhaustion");
    fixture.read_error = 0;
    check(isam_cursor_read(by_id, &row, &slot, ISAM_CURR) && row.id == 380,
        "backend miss preserves position");
    row.id = 12;
    check(isam_cursor_read(by_id, &row, &slot, ISAM_GE) && row.id == 380 &&
        isam_cursor_read(by_id, &row, &slot, ISAM_NEXT) && row.id == 381 &&
        isam_cursor_read(by_id, &row, &slot, ISAM_PREV) && row.id == 380,
        "GE remembers hit, reversal crosses gap");
    row.id = 12;
    slot = 888;
    check(!isam_cursor_read(by_id, &row, &slot, ISAM_EQ) && errno == ENOENT &&
        slot == 888 && row.id == 12 &&
        !isam_cursor_read(by_id, &row, &slot, ISAM_PREV) && errno == ENODATA,
        "failed keyed read clears position");
    row.id = 380;
    check(isam_cursor_start(by_id, &row, 0, ISAM_GT) &&
        isam_cursor_read(by_id, &row, NULL, ISAM_CURR) && row.id == 381 &&
        isam_cursor_read(by_id, &row, NULL, ISAM_GT) && row.id == 382,
        "zero means full key, direct GT");
    row = (struct user){ .name = "user-02zzz" };
    fixture.reject_size = sizeof row;
    check(isam_cursor_start(by_name, &row, 7, ISAM_EQ) == success,
        "prefix start avoids payload");
    fixture.reject_size = 0;
    check(isam_cursor_read(by_name, &row, &slot, ISAM_CURR) && slot == 299 &&
        isam_cursor_read(by_name, &row, &slot, ISAM_NEXT) && slot == 298,
        "descending prefix keeps full hit");
    check(isam_cursor_start(by_name, &row, 7, ISAM_GT) &&
        isam_cursor_read(by_name, &row, &slot, ISAM_NEXT) && slot == 199,
        "descending GT skips prefix");
    row = (struct user){ .name = "user-99" };
    check(!isam_cursor_start(by_name, &row, 7, ISAM_EQ) && errno == ENOENT &&
        !isam_cursor_read(by_name, &row, NULL, ISAM_CURR) && errno == ENODATA &&
        isam_cursor_start(by_name, &row, 7, ISAM_GE) &&
        isam_cursor_read(by_name, &row, &slot, ISAM_CURR) && slot == 620,
        "missing descending prefix and restart");
    row = (struct user){ .name = "boa" };
    row.name[3] = 't';
    check(isam_cursor_start(by_name, &row, strlen("boa"), ISAM_EQ) &&
        isam_cursor_read(by_name, &row, &slot, ISAM_NEXT) && slot == 1 &&
        !strcmp(row.name, "boa"), "three significant bytes of boat");
    check(!isam_cursor_start(by_name, &row, 3, ISAM_GT) && errno == ENOENT,
        "descending GT past last prefix");
    check(isam_cursor_close(by_id) && isam_cursor_close(by_name),
        "early indexed close");
    struct isam_cursor *cursor = isam_cursor_open(file, ISAM_INDEX_PHYSICAL);
    check(cursor && isam_cursor_start(cursor, NULL, 0, ISAM_FIRST), "position before find");
    check(!isam_cursor_read(cursor, &row, NULL, ISAM_GE) && errno == ENOTSUP &&
        !isam_cursor_start(cursor, &row, 0, ISAM_EQ) && errno == ENOTSUP,
        "keyed modes preserve physical position");

    for (uint64_t i = 4; i <= 620; i++) {
        struct user key = { .id = 1000 - i };
        char name[32] = {0};
        snprintf(name, sizeof name, "user-%04u", (unsigned)i);
        check(isam_record_find(other, ISAM_INDEX_PRIMARY, &key, &slot) &&
            slot == i && !memcmp(key.name, name, sizeof name),
            "find primary across leaf splits");
        key.id = 0;
        check(isam_record_find(file, 64, &key, &slot) &&
            slot == i && key.id == 1000 - i, "find descending secondary");
    }

    check(isam_cursor_read(cursor, &row, &slot, ISAM_CURR) && slot == 1 && row.id == 1 &&
        isam_cursor_close(cursor), "find preserves cursor position");

    row = (struct user){ .name = "boa" };
    slot = 777;
    fixture.read_error = EACCES;
    check(!isam_record_find(other, 64, &row, &slot) && errno == EACCES &&
        slot == 777, "lookup read error");
    const struct isam_error *error_info = isam_last_error(env);
    check(error_info && error_info->operation == ISAM_IO_READ &&
        error_info->component == ISAM_COMPONENT_IDX, "lookup index diagnostic");
    fixture.read_error = 0;
    check(isam_record_find(other, 64, &row, &slot) && slot == 1 &&
        row.id == 1 && fixture.writes == writes_before, "read boa after retry");
    row.name[31] = 'x';
    check(!isam_record_find(file, 64, &row, &slot) && errno == ENOENT &&
        slot == 1 && row.name[31] == 'x', "compare full byte field");
    check(isam_file_close(other) && isam_file_close(file), "close users");
    check(isam_env_unbind(env) && isam_env_bind_readonly(env, dir),
        "reopen users read-only");
    file = isam_file_open(env, "users");
    check(file && !isam_record_update_key(file, &row) && errno == EROFS,
        "read-only key update");
    check(file && !isam_record_delete_key(file, &row) && errno == EROFS,
        "read-only key delete");
    by_name = isam_cursor_open(file, 64);
    check(by_name != NULL, "reopen descending cursor");
    for (uint64_t i = 620; i > 0; i--)
        check(isam_cursor_read(by_name, &row, &slot, i == 620 ? ISAM_FIRST : ISAM_NEXT)
            && slot == i, "descending scan across leaves");

    check(!isam_cursor_read(by_name, &row, &slot, ISAM_NEXT) && errno == ENOENT &&
        !isam_cursor_read(by_name, &row, &slot, ISAM_CURR) && errno == ENODATA,
        "indexed exhaustion");
    for (uint64_t i = 1; i <= 620; i++)
        check(isam_cursor_read(by_name, &row, &slot, i == 1 ? ISAM_LAST : ISAM_PREV)
            && slot == i, "restart and reverse across leaves");

    check(!isam_cursor_read(by_name, &row, &slot, ISAM_PREV) && errno == ENOENT &&
        isam_cursor_close(by_name), "reverse exhaustion");
    row = (struct user){ .name = "boa" };
    check(file && isam_record_find(file, 64, &row, &slot) && slot == 1 &&
        row.id == 1 && isam_file_close(file), "read-only secondary lookup");
    check(isam_env_unbind(env) && isam_env_bind(env, dir), "reopen writer");
    struct isam_check_error error;
    check(isam_check_pair(&ops, base, &error) == success, "check both trees");
    int fd = open(dat, O_RDWR);
    off_t pos = ISAM_DAT_PREFIX_LEN + 1 + offsetof(struct user, name);
    check(fd >= 0 && pwrite(fd, "x", 1, pos) == 1 &&
        !isam_check_pair(&ops, base, &error) && errno == EIO,
        "detect stale username");
    file = isam_file_open(env, "users");
    slot = 888;
    row = (struct user){ .name = "boa" };
    by_name = isam_cursor_open(file, 64);
    check(by_name && !isam_cursor_read(by_name, &row, &slot, ISAM_LAST) &&
        errno == EIO && slot == 888 && isam_cursor_close(by_name), "stale cursor hit");
    row = (struct user){ .id = 1 };
    check(!isam_record_update_key(file, &row) && errno == EIO &&
        fixture.writes == writes_before, "reject stale secondary on update");
    check(!isam_record_delete_key(file, &row) && errno == EIO &&
        fixture.writes == writes_before, "reject stale secondary before writes");
    row = (struct user){ .name = "boa" };
    check(file && !isam_record_find(file, 64, &row, &slot) && errno == EIO &&
        slot == 888 && isam_file_close(file), "reject mismatched key");
    check(pwrite(fd, "b", 1, pos) == 1 &&
        pwrite(fd, "\0", 1, ISAM_DAT_PREFIX_LEN) == 1, "mark stale slot");
    file = isam_file_open(env, "users");
    row = (struct user){ .id = 1 };
    check(file && !isam_record_find(file, 1, &row, &slot) && errno == EIO &&
        slot == 888 && isam_file_close(file), "deleted hit is not a miss");
    check(pwrite(fd, "\1", 1, ISAM_DAT_PREFIX_LEN) == 1 && !close(fd),
        "restore users");

    file = isam_file_open(env, "users");
    other = isam_file_open(env, "users");
    row = (struct user){ .id = 5001, .name = "boa" };
    check(file && other && !isam_record_insert(file, &row, &slot) &&
        errno == EEXIST, "duplicate after reopen");
    row = (struct user){ .id = 5000, .name = "new" };
    fixture.budget = 1 + sizeof row + ISAM_IDX_PAGE_SIZE;
    slot = 777;
    check(!isam_record_insert(file, &row, &slot) && errno == ENOSPC &&
        !fixture.budget && slot == 777, "fail after primary write");
    check(!isam_record_get(other, 1, &row) && errno == EIO,
        "failed pair blocks physical reads");
    check(!isam_record_find(other, 1, &row, &slot) && errno == EIO && slot == 777,
        "failed pair blocks other handle");
    check(isam_file_close(file) && isam_file_close(other), "close failed pair");
    check(!isam_check_pair(&ops, base, &error) && errno == EIO,
        "detect missing secondary entry");
    check(isam_env_unbind(env) && !unlink(dat) && !unlink(idx) && !rmdir(dir),
        "remove users");
    isam_env_free(env);
}

static void check_comment_cursor(void)
{
    struct comment {
        uint32_t owner, text, id;
    };
    static const struct isam_table_spec spec = {
        .name = "comments", .min_len = sizeof(struct comment),
        .max_len = sizeof(struct comment),
        .indexes[1] = { .flags = ISAM_INDEX_UNIQUE, .parts = {
            { .part_len = 4, .key_type = ISAM_KEY_UINT },
            { .record_offset = offsetof(struct comment, id),
                .part_len = 4, .key_type = ISAM_KEY_UINT }
        }}
    };
    char dir[] = "./isam-comments-XXXXXX", path[128];
    check(mkdtemp(dir) != NULL, "comment directory");
    struct isam_env *env = isam_env_open(dir);
    check(env != NULL, "comment env");
    struct isam_file *file = isam_file_build_from_spec(env, &spec);
    check(file != NULL, "build comments");
    struct isam_cursor *p = isam_cursor_open(file, 1);
    const struct comment rows[] = {{7, 9, 30}, {8, 8, 1}, {7, 7, 10}};
    uint64_t slot;
    check(p && isam_record_insert(file, &rows[0], &slot), "first comment");
    struct comment row = {7, 0, 30};
    check(isam_cursor_read(p, &row, NULL, ISAM_EQ) && row.text == 9 &&
        !isam_cursor_read(p, &row, NULL, ISAM_NEXT) && errno == ENOENT,
        "single comment and EOF");
    check(isam_record_insert(file, &rows[1], &slot) &&
        isam_record_insert(file, &rows[2], &slot), "more comments");
    row = (struct comment){7, 0, 20};
    check(isam_cursor_start(p, &row, 8, ISAM_GT) &&
        isam_cursor_read(p, &row, &slot, ISAM_PREV) && slot == 1 &&
        row.owner == 7 && row.id == 30 && row.text == 9 &&
        isam_cursor_read(p, &row, NULL, ISAM_NEXT) && row.owner == 8,
        "full composite start and owner boundary");
    row = (struct comment){7, 0, 20};
    check(isam_cursor_read(p, &row, NULL, ISAM_GT) && row.id == 30 &&
        isam_cursor_read(p, &row, NULL, ISAM_PREV) && row.id == 10,
        "direct composite GT and reverse");
    row = (struct comment){7, 0, 999};
    check(isam_cursor_start(p, &row, sizeof row.owner, ISAM_EQ) &&
        row.id == 999, "owner prefix ignores suffix");
    for (size_t n = 1; n < sizeof row.owner + sizeof row.id; n++) {
        if (n == sizeof row.owner)
            continue;

        check(!isam_cursor_start(p, &row, n, ISAM_GE) && errno == ENOTSUP,
            "partial integer rejected");
    }

    check(isam_cursor_read(p, &row, &slot, ISAM_NEXT) && row.id == 10 &&
        isam_cursor_read(p, &row, &slot, ISAM_NEXT) && row.id == 30 &&
        isam_cursor_read(p, &row, &slot, ISAM_NEXT) && row.owner == 8,
        "pending prefix survives errors and does not limit the scan");
    row = (struct comment){7, 0, 0};
    check(isam_cursor_start(p, &row, 4, ISAM_GT) &&
        isam_cursor_read(p, &row, NULL, ISAM_PREV) && row.owner == 8 &&
        isam_cursor_read(p, &row, NULL, ISAM_PREV) && row.id == 30,
        "GT skips owner and PREV crosses boundary");
    row = (struct comment){7, 0, 20};
    check(isam_cursor_start(p, &row, 4, ISAM_EQ) &&
        !isam_cursor_read(p, &row, NULL, ISAM_EQ) && errno == ENOENT,
        "keyed read uses both fields after prefix start");
    check(isam_cursor_close(p) && isam_file_close(file) && isam_env_close(env),
        "close comments");
    snprintf(path, sizeof path, "%s/comments.dat", dir);
    check(!unlink(path), "remove comments data");
    snprintf(path, sizeof path, "%s/comments.idx", dir);
    check(!unlink(path) && !rmdir(dir), "remove comments index");
}

/* Packed key: signed group, then 238 descending bytes. The final
 * two bytes distinguish 512 members, spanning several subtrees. */
static void check_prefix_runs(void)
{
    struct member {
        unsigned char name[238];
        uint16_t marker;
        int16_t group;
    };
    static const struct isam_table_spec spec = {
        .name = "members", .min_len = sizeof(struct member),
        .max_len = sizeof(struct member),
        .indexes[1] = { .flags = ISAM_INDEX_UNIQUE, .parts = {
            { .record_offset = offsetof(struct member, group),
                .part_len = 2, .key_type = ISAM_KEY_SINT },
            { .part_len = 238, .key_type = ISAM_KEY_BYTES, .descending = true }
        }}
    };
    char dir[] = "./isam-prefix-XXXXXX", path[128];
    check(mkdtemp(dir) != NULL, "prefix directory");
    struct isam_env *env = isam_env_open(dir);
    check(env != NULL, "prefix environment");
    struct isam_file *file = isam_file_build_from_spec(env, &spec);
    check(file != NULL, "prefix file");
    struct isam_cursor *p = isam_cursor_open(file, 1);
    struct member row = {0};
    check(p && !isam_cursor_start(p, &row, 1, ISAM_GE) && errno == ENOTSUP &&
        !isam_cursor_start(p, &row, 2, ISAM_GE) && errno == ENOENT,
        "validate before empty lookup");
    uint64_t slot;
    for (int16_t group = -1; group <= 1; group++) {
        for (uint16_t i = 0; i < 512; i++) {
            row = (struct member){ .group = group, .marker = i };
            row.name[236] = (unsigned char)(i >> 8);
            row.name[237] = (unsigned char)(i & 255);
            check(isam_record_insert(file, &row, &slot) == success, "prefix member");
        }
    }

    for (size_t len = 2; len <= 240; len++) {
        struct member query = { .marker = 999 };
        query.name[237] = 42;
        unsigned first = len < 239 ? 511 : len == 239 ? 255 : 42;
        check(isam_cursor_start(p, &query, len, ISAM_EQ) &&
            isam_cursor_read(p, &row, &slot, ISAM_NEXT) && row.group == 0 &&
            row.marker == first && slot == 513 + first,
            "EQ at first matching member");
        check(isam_cursor_start(p, &query, len, ISAM_GE) &&
            isam_cursor_read(p, &row, NULL, ISAM_PREV) && row.marker == first &&
            row.group == 0, "GE at first matching member");
        check(isam_cursor_start(p, &query, len, ISAM_GT) &&
            isam_cursor_read(p, &row, NULL, ISAM_CURR) &&
            row.group == (len < 240 ? 1 : 0) &&
            row.marker == (len < 240 ? 511 : 41), "GT after entire group");
    }

    row = (struct member){0};
    row.name[236] = 1;
    check(isam_cursor_start(p, &row, 239, ISAM_GT) &&
        isam_cursor_read(p, &row, NULL, ISAM_NEXT) && row.marker == 255 &&
        isam_cursor_read(p, &row, NULL, ISAM_PREV) && row.marker == 256,
        "strict upper bound inside descending part");
    for (int16_t group = -1; group <= 1; group++) {
        for (uint16_t i = 0; i < 512; i++) {
            row = (struct member){ .group = group };
            row.name[236] = (unsigned char)(i >> 8);
            row.name[237] = (unsigned char)(i & 255);
            check(isam_record_delete_key(file, &row) == success, "drain prefix tree");
        }
    }

    check(!isam_cursor_read(p, &row, NULL, ISAM_FIRST) && errno == ENOENT &&
        isam_record_insert(file, &row, &slot) && slot == 1536 &&
        isam_cursor_read(p, &row, NULL, ISAM_LAST), "recreate root and reuse slot");
    check(isam_cursor_close(p) && isam_file_close(file) && isam_env_close(env),
        "close prefix file");
    struct isam_check_error error;
    snprintf(path, sizeof path, "%s/members", dir);
    check(isam_check_pair(isam_io_posix_ops(), path, &error) == success,
        "check contracted tree and record stack");
    snprintf(path, sizeof path, "%s/members.dat", dir);
    check(!unlink(path), "remove prefix data");
    snprintf(path, sizeof path, "%s/members.idx", dir);
    check(!unlink(path) && !rmdir(dir), "remove prefix index");
}

static void check_table_spec(void)
{
    static const struct isam_table_spec tables[] = {
        { .name = "data", .min_len = 8, .max_len = 8,
          .indexes = {
              [ISAM_INDEX_PRIMARY] = { .flags = ISAM_INDEX_UNIQUE,
                  .parts = {{ .part_len = 8, .key_type = ISAM_KEY_UINT }} },
              [5] = { .flags = ISAM_INDEX_DUPLICATES, .parts = {
                  { .record_offset = 4, .part_len = 4, .key_type = ISAM_KEY_SINT,
                    .descending = true, .byte_order = ISAM_KEY_BIG_ENDIAN },
                  { .part_len = 4, .key_type = ISAM_KEY_BYTES }
              }}
          }},
        { .name = "data", .min_len = 8, .max_len = 8,
          .indexes[ISAM_MAX_INDEXES] = { .flags = ISAM_INDEX_UNIQUE,
              .parts = {{ .part_len = 8, .key_type = ISAM_KEY_BYTES }} }}
    };
    char dir[] = "./isam-spec-XXXXXX";
    char base[128], dat[128], idx[128];
    check(mkdtemp(dir) != NULL, "spec directory");
    snprintf(base, sizeof base, "%s/data", dir);
    snprintf(dat, sizeof dat, "%s/data.dat", dir);
    snprintf(idx, sizeof idx, "%s/data.idx", dir);
    struct isam_env *env = isam_env_open(dir);
    check(env != NULL, "spec environment");

    struct isam_table_spec bad = tables[0];
    bad.indexes[0] = bad.indexes[1];
    check(!isam_file_build_from_spec(env, &bad) && errno == EINVAL,
        "reserve the physical selector");
    bad = tables[0];
    bad.indexes[5].flags = 0;
    check(!isam_file_build_from_spec(env, &bad) && errno == EINVAL,
        "reject parts without index flags");
    bad = tables[0];
    bad.indexes[5].parts[2].key_type = ISAM_KEY_BYTES;
    check(!isam_file_build_from_spec(env, &bad) && errno == EINVAL,
        "reject partially initialized part");
    bad = tables[0];
    bad.indexes[5].parts[0] = (struct isam_key_part){0};
    check(!isam_file_build_from_spec(env, &bad) && errno == EINVAL,
        "reject gap in composite key");
    bad.indexes[5].parts[1] = (struct isam_key_part){0};
    check(!isam_file_build_from_spec(env, &bad) && errno == EINVAL,
        "reject empty index");

    for (size_t i = 0; i < sizeof tables / sizeof tables[0]; i++) {
        struct isam_file *file = isam_file_build_from_spec(env, &tables[i]);
        check(file && isam_file_close(file), "build and close spec");
        check(!isam_file_build_from_spec(env, &tables[i]) && errno == EEXIST,
            "exclusive spec build");
        struct isam_check_error error;
        check(isam_check_pair(isam_io_posix_ops(), base, &error) == success,
            "paired check after spec build");
        file = isam_file_open(env, tables[i].name);
        check(file != NULL, "reopen spec");
        if (i == 0) {
            unsigned char key[8] = {0};
            check(!isam_record_delete_key(file, key) && errno == ENOTSUP,
                "duplicate delete deferred");
            check(!isam_cursor_open(file, 5) && errno == ENOTSUP,
                "duplicate cursor deferred");
        }

        const struct isam_schema *schema = isam_file_get_schema(file);
        for (uint32_t id = 1; id <= ISAM_MAX_INDEXES; id++) {
            const struct isam_index_def *index = isam_schema_get_index(schema, id);
            const struct isam_index_spec *spec = &tables[i].indexes[id];
            check((index != NULL) == (spec->flags != 0), "sparse index ID");
            if (!index)
                continue;

            check(isam_index_def_get_flags(index) == spec->flags &&
                isam_index_def_get_nparts(index) == (id == 5 ? 2 : 1),
                "index flags and part count");
            for (size_t j = 0; j < isam_index_def_get_nparts(index); j++) {
                const struct isam_key_part *a = isam_index_def_get_part(index, j);
                const struct isam_key_part *b = &spec->parts[j];
                check(a->record_offset == b->record_offset &&
                    a->part_len == b->part_len && a->key_type == b->key_type &&
                    a->descending == b->descending &&
                    a->byte_order == (id == 1 ? ISAM_NATIVE_ORDER : b->byte_order),
                    "persisted spec part");
            }
        }

        check(isam_file_close(file) && !unlink(dat) && !unlink(idx),
            "remove spec files");
    }

    check(isam_env_close(env) && !rmdir(dir), "remove spec directory");
}

static void check_stored_definitions(const char *program)
{
    assert(program != NULL && *program != '\0');

    char dir[] = "./isam-def-XXXXXX";
    char base[128], dat[128], idx[128];
    check(mkdtemp(dir) != NULL, "schema directory");
    check(snprintf(base, sizeof base, "%s/data", dir) > 0 &&
        snprintf(dat, sizeof dat, "%s.dat", base) > 0 &&
        snprintf(idx, sizeof idx, "%s.idx", base) > 0, "schema paths");
    struct isam_env *env = isam_env_new();
    struct isam_file *file = isam_file_new();
    struct isam_schema *schema = isam_schema_new(8, 8);
    check(env && file && schema, "schema objects");
    struct insert_fixture fixture = { .max_write = 71 };
    struct isam_io_ops ops = *isam_io_posix_ops();
    ops.write_at = insert_fixture_write;
    ops.context = &fixture;
    isam_env_set_io_ops(env, &ops);
    check(isam_env_bind(env, dir) == success, "open schema directory");

    uint32_t id;
    check(isam_schema_add_index(schema, ISAM_INDEX_DUPLICATES, &id) &&
        id == 2 && isam_schema_add_index_part(schema, id, 4, 4,
            ISAM_KEY_UINT | ISAM_KEY_BIG_ENDIAN | ISAM_KEY_DESCENDING) &&
        isam_schema_add_index_part(schema, id, 0, 4, ISAM_KEY_BYTES),
        "build secondary");
    const size_t budgets[] = {128, 129, 543, 544, 545};
    for (size_t i = 0; i < sizeof budgets / sizeof budgets[0]; i++) {
        fixture.budget = budgets[i];
        check(!isam_file_build(env, "data", schema) && errno == ENOSPC,
            "schema create fault");
        check(access(dat, F_OK) == -1 && errno == ENOENT &&
            access(idx, F_OK) == -1 && errno == ENOENT, "schema cleanup");
    }

    fixture.budget = SIZE_MAX;
    check(build_and_close(env, "data", schema) == success,
        "secondary-only creation");
    isam_schema_free(schema);
    int fd = open(dat, O_RDWR);
    check(fd >= 0, "inspect schema");
    static const unsigned char expected[416] = {
        [0] = 2, [4] = 2, [8] = 2,
        [32] = 4, [40] = 4, [48] = 2, [52] = 0x10, [53] = 1,
        [64] = 4, [72] = 1
    };
    unsigned char raw[416];
    check(pread(fd, raw, 416, 128) == 416 && isam_all_zero(raw, 416) &&
        pread(fd, raw, 416, 544) == 416 && !memcmp(raw, expected, 416),
        "secondary bytes and missing primary");

    struct isam_check_error error;
    check(isam_check(env, dat) && isam_check_pair(&ops, base, &error) &&
        isam_file_bind(file, env, "data"), "check and open secondary");
    unsigned char probe[8] = {0};
    uint64_t unchanged = 77;
    check(!isam_record_find(file, 2, probe, &unchanged) && errno == ENOTSUP &&
        unchanged == 77, "duplicate lookup deferred");
    uint64_t rid = 77;
    const unsigned char record[8] = {1};
    size_t writes = fixture.writes;
    check(!isam_record_insert(file, record, &rid) &&
        errno == ENOTSUP && rid == 77, "indexed insert");
    check(!isam_record_update(file, 1, record) &&
        errno == ENOTSUP, "indexed update");
    check(!isam_record_delete(file, 1) && errno == ENOTSUP &&
        fixture.writes == writes, "indexed delete or unexpected writes");
    check(isam_unique_id(file, &rid) && rid == 1 && isam_file_unbind(file),
        "independent application counter");
    check(pread(fd, raw, 416, 544) == 416 && !memcmp(raw, expected, 416),
        "counter changed secondary");

    const off_t offsets[] = {544, 544 + 32, 544 + 76, 26752, 32767};
    for (size_t i = 0; i < sizeof offsets / sizeof offsets[0]; i++) {
        unsigned char saved, invalid = 9;
        off_t pos = offsets[i];
        check(pread(fd, &saved, 1, pos) == 1 &&
            pwrite(fd, &invalid, 1, pos) == 1, "damage stored schema");
        check(!isam_file_bind(file, env, "data") && errno == EIO &&
            !isam_check(env, dat) && errno == EIO &&
            !isam_check_pair(&ops, base, &error) && errno == EIO,
            "invalid persisted schema");
        check(pwrite(fd, &saved, 1, pos) == 1, "restore stored schema");
    }

    check(close(fd) == 0 && isam_file_bind(file, env, "data") &&
        isam_schema_get_index(isam_file_get_schema(file), 2) &&
        isam_file_unbind(file), "retry after invalid schema");
    check(unlink(dat) == 0 && unlink(idx) == 0, "remove secondary");

    schema = isam_schema_new(8, 8);
    check(schema && isam_schema_add_primary(schema, ISAM_INDEX_UNIQUE) &&
        isam_schema_add_index_part(schema, 1, 0, 8, ISAM_KEY_BYTES) &&
        build_and_close(env, "data", schema), "primary-only creation");
    isam_schema_free(schema);
    check(isam_file_bind(file, env, "data") &&
        isam_record_insert(file, record, &rid) && rid == 1 &&
        isam_file_unbind(file), "primary-only insert");
    check(unlink(dat) == 0 && unlink(idx) == 0, "remove primary");

    schema = isam_schema_new(8, 8);
    check(schema && isam_schema_add_primary(schema, ISAM_INDEX_UNIQUE) &&
        isam_schema_add_index_part(schema, 1, 0, 8,
            ISAM_KEY_SINT | ISAM_KEY_LITTLE_ENDIAN),
        "full schema primary");
    for (uint32_t i = 2; i <= 64; i++) {
        check(isam_schema_add_index(schema, ISAM_INDEX_DUPLICATES, &id) &&
            id == i && isam_schema_add_index_part(schema, id, (i - 1) % 8, 1,
                ISAM_KEY_BYTES) && isam_schema_add_index_part(schema,
                id, (i - 1) / 8, 1,
                ISAM_KEY_UINT | ISAM_KEY_BIG_ENDIAN | ISAM_KEY_DESCENDING),
            "full schema secondary");
    }

    check(build_and_close(env, "data", schema) == success, "all slots");
    isam_schema_free(schema);
    struct get_fixture read_fault = {
        .max_read = 97, .read_error = EACCES, .interrupts = 2
    };
    struct isam_io_ops reader = *isam_io_posix_ops();
    reader.context = &read_fault;
    reader.read_at = get_fixture_read;
    const size_t limits[] = {544, 26336, 26751, 26752, 32767};
    for (size_t i = 0; i < sizeof limits / sizeof limits[0]; i++) {
        read_fault.budget = limits[i];
        check(!isam_check_pair(&reader, base, &error) && errno == EACCES,
            "read error after decoding definitions");
    }

    read_fault.budget = SIZE_MAX;
    check(isam_check_pair(&reader, base, &error) && !read_fault.interrupts &&
        isam_file_bind(file, env, "data"), "all slots and short reads");
    check(isam_file_unbind(file) == success, "close full schema");
    check(isam_env_unbind(env) == success, "release schema directory");
    run_persistence_process(program, "--schema-full", dir);
    check(isam_env_bind(env, dir) == success, "reclaim schema directory");

    /* Simulate gaps in a disposable file until drop is implemented. */
    fd = open(dat, O_RDWR);
    check(fd >= 0, "open schema fixture");
    const unsigned char empty[416] = {0};
    for (uint32_t i = 1; i <= 63; i++) {
        if (i == 2)
            continue;

        off_t offset = 128 + (i - 1) * 416;
        check(pwrite(fd, empty, sizeof empty, offset) == 416,
            "clear definition slot");
    }

    check(close(fd) == 0 && isam_check_pair(&ops, base, &error),
        "check schema with gaps");
    check(isam_env_unbind(env) == success, "release schema directory");
    run_persistence_process(program, "--schema-sparse", dir);
    check(isam_env_bind(env, dir) == success, "reclaim schema directory");
    check_roots(base, dat, idx, env);
    check(unlink(dat) == 0 && unlink(idx) == 0, "remove sparse schema");
    puts("ISAM schema discovery across exec, full and sparse: OK");

    schema = isam_schema_new(8, 8);
    check(schema && build_and_close(env, "data", schema) &&
        isam_file_bind(file, env, "data") &&
        isam_record_insert(file, record, &rid) && rid == 1 &&
        isam_file_unbind(file), "reuse handle without definitions");
    isam_schema_free(schema);
    check(isam_env_unbind(env) == success, "close schema environment");
    isam_file_free(file);
    isam_env_free(env);
    check(unlink(dat) == 0 && unlink(idx) == 0 && rmdir(dir) == 0,
        "remove schema fixture");
    puts("ISAM persistent definitions and indexed mutation guards: OK");
}

int main(int argc, char *argv[])
{
    assert(argc > 0);
    assert(argv != NULL && argv[0] != NULL);

    if (argc == 3 && strcmp(argv[1], "--id-exit") == 0) {
        struct isam_env *env = isam_env_open(argv[2]);
        check(env != NULL, "open ID exit environment");
        struct isam_file *file = isam_file_open(env, "data");
        uint64_t id;
        check(file && isam_unique_id(file, &id) && id == 1, "reserve before exit");
        _exit(EXIT_SUCCESS);
    }

    if (argc == 3 && (strcmp(argv[1], "--hello-seed") == 0 ||
        strcmp(argv[1], "--hello-check") == 0)) {
        struct saved_greeting {
            uint64_t id;
            char text[16];
        };
        const bool seed = strcmp(argv[1], "--hello-seed") == 0;
        struct isam_env *env = seed ? isam_env_open(argv[2]) :
            isam_env_open_readonly(argv[2]);
        check(env != NULL, "open example directory");
        struct isam_file *file = isam_file_open(env, "hello");
        check(file != NULL, "open example file");
        struct saved_greeting row = { .text = "Keep me" };
        check(isam_schema_get_max_len(isam_file_get_schema(file)) == sizeof row,
            "expected greeting record size");
        if (seed) {
            uint64_t slot;
            check(!isam_record_get(file, 1, &row) && errno == ENOENT,
                "expected deleted greeting");
            check(isam_unique_id(file, &row.id) && row.id == 17,
                "allocate next greeting ID after delete");
            check(isam_record_insert(file, &row, &slot) && slot == 1,
                "reuse first slot for existing greeting");
        } else {
            check(isam_record_get(file, 1, &row) &&
                row.id == 17 && memcmp(row.text, "Keep me", sizeof "Keep me") == 0,
                "keep existing greeting and ID");
            check(!isam_record_get(file, 2, &row) && errno == ENOENT,
                "delete only the new greeting");
        }

        check(isam_file_close(file) && isam_env_close(env), "close example");
        return EXIT_SUCCESS;
    }

    if (argc == 3 && (strcmp(argv[1], "--schema-full") == 0 ||
        strcmp(argv[1], "--schema-sparse") == 0)) {
        read_stored_schema(argv[2], strcmp(argv[1], "--schema-sparse") == 0);
        return EXIT_SUCCESS;
    }

    if (argc == 3 && strcmp(argv[1], "--persist-write") == 0) {
        persistence_write(argv[2]);
        return EXIT_SUCCESS;
    }

    if (argc == 3 && strcmp(argv[1], "--persist-read") == 0) {
        persistence_read(argv[2]);
        return EXIT_SUCCESS;
    }

    check(argc == 1, "unexpected test arguments");

    check_env();
    check_schema();
    check_definition_bytes();
    check_bad_definition();
    check_definition_slots();
    check_unique_insert();
    check_comment_cursor();
    check_prefix_runs();
    check_vote_insert();
    check_key_delete();
    check_key_update();
    check_table_spec();
    check_stored_definitions(argv[0]);
    check_schema_indexes();
    check_schema_index_parts();
    check_schema_key_directions();
    check_key_length();
    check_key_extraction();
    check_key_bounds();
    check_key_comparison();
    check_composite_keys();
    check_text_comparison();
    check_io();
    check_exact_io();
    check_posix_lifecycle();
    check_dat_header();
    check_slot_limits();
    check_idx_header();
    check_idx_lifecycle();
    check_idx_pages();
    check_bitset();
    check_page_cycle();
    check_pair_reuse();
    check_pair_failures();
    check_unique_ids();
    check_file_paths();
    check_file_lifecycle();
    check_record_insert();
    check_record_get();
    check_record_update();
    check_record_delete();
    check_physical_cursors();
    check_persistence(argv[0]);
    check_data_file();
    return EXIT_SUCCESS;
}
#endif
