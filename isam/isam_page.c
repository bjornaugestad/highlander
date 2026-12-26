#include "isam_idx.h"
#include "isam_node.h"
#include "isam_bitset.h"
#include "isam_check_internal.h"
#include "isam_codec.h"
#include <string.h>

/* IDX-FREE-2. All page numbers have been checked against file
 * geometry before use, except the append position checked below.
 */
enum {
    COUNT = 4,
    NEXT = 8,
    IDS = 16,
    CAPACITY = (ISAM_IDX_PAGE_SIZE - IDS) / 8
};

_Static_assert(CAPACITY == 510, "Unexpected index list capacity");

static off_t page_offset(uint64_t id)
{
    assert(id > 0);
    assert(id <= INT64_MAX / ISAM_IDX_PAGE_SIZE);

    return (off_t)id * ISAM_IDX_PAGE_SIZE;
}

static status_t write_dictionary(const struct isam_io_ops *ops, int fd,
    const struct isam_idx_header *header)
{
    assert(ops != NULL && fd >= 0);
    assert(header != NULL);

    unsigned char buf[ISAM_IDX_PAGE_SIZE];
    if (!isam_idx_header_encode(buf, sizeof buf, header))
        return failure;

    return isam_io_write_exact(ops, fd, 0, buf, sizeof buf);
}

status_t isam_idx_set_root(const struct isam_io_ops *ops, int fd,
    uint32_t index_id, uint64_t root)
{
    assert(ops != NULL && fd >= 0);
    assert(index_id >= 1 && index_id <= ISAM_MAX_INDEXES);

    struct isam_idx_header header;
    uint64_t npages;
    if (!isam_idx_read_metadata(ops, fd, &header, &npages))
        return failure;

    if (root >= npages)
        return fail(EIO);

    header.roots[index_id - 1] = root;
    return write_dictionary(ops, fd, &header);
}

static bool is_root(const struct isam_idx_header *header, uint64_t id)
{
    assert(header != NULL && id > 0);

    for (size_t i = 0; i < ISAM_MAX_INDEXES; i++) {
        if (header->roots[i] == id)
            return true;
    }

    return false;
}

static bool valid_link(uint64_t id, uint64_t next, uint64_t npages)
{
    assert(id > 0 && id < npages);

    return !next || (next >= ISAM_FIRST_DYNAMIC && next < npages && next != id);
}

static status_t read_list(const struct isam_io_ops *ops, int fd,
    uint64_t npages, uint64_t id, unsigned char *buf)
{
    assert(ops != NULL && fd >= 0);
    assert(buf != NULL);
    assert(id > 0 && id < npages);

    if (!isam_io_read_exact(ops, fd, page_offset(id), buf, ISAM_IDX_PAGE_SIZE))
        return failure;

    uint64_t count = isam_decode_uint(buf + COUNT, 4);
    uint64_t next = isam_decode_uint(buf + NEXT, 8);
    if (isam_decode_uint(buf, 4) != ISAM_LIST || count > CAPACITY ||
        (id != ISAM_PAGE_TOP && count != CAPACITY) ||
        !valid_link(id, next, npages))
        return fail(EIO);

    for (size_t i = 0; i < CAPACITY; i++) {
        uint64_t entry = isam_decode_uint(buf + IDS + i * 8, 8);
        if (i >= count) {
            if (entry != 0)
                return fail(EIO);

            continue;
        }

        if (entry < ISAM_FIRST_DYNAMIC || entry >= npages ||
            entry == id || entry == next)
            return fail(EIO);
    }

    return success;
}

static status_t check_marker(const struct isam_io_ops *ops, int fd,
    uint64_t id, uint64_t next, uint64_t slot)
{
    assert(ops != NULL && fd >= 0);
    assert(id >= ISAM_FIRST_DYNAMIC && slot < CAPACITY);

    unsigned char marker[ISAM_IDX_PAGE_SIZE];
    if (!isam_io_read_exact(ops, fd, page_offset(id), marker, sizeof marker))
        return failure;

    if (isam_decode_uint(marker, 4) != ISAM_LISTED ||
        isam_decode_uint(marker + COUNT, 4) != slot ||
        isam_decode_uint(marker + NEXT, 8) != next ||
        !isam_all_zero(marker + IDS, sizeof marker - IDS))
        return fail(EIO);

    return success;
}

status_t isam_idx_page_alloc(const struct isam_io_ops *ops, int fd,
    uint64_t *out_id)
{
    assert(ops != NULL);
    assert(fd >= 0);
    assert(out_id != NULL);

    struct isam_idx_header header;
    uint64_t npages;
    if (!isam_idx_read_metadata(ops, fd, &header, &npages))
        return failure;

    unsigned char buf[ISAM_IDX_PAGE_SIZE];
    if (!read_list(ops, fd, npages, ISAM_PAGE_TOP, buf))
        return failure;

    uint64_t count = isam_decode_uint(buf + COUNT, 4);
    uint64_t next = isam_decode_uint(buf + NEXT, 8);
    uint64_t id;
    if (count) {
        count--;
        unsigned char *entry = buf + IDS + count * 8;
        id = isam_decode_uint(entry, 8);
        if (is_root(&header, id))
            return fail(EIO);

        if (!check_marker(ops, fd, id, next, count))
            return failure;

        isam_encode_uint(buf + COUNT, 4, count);
        memset(entry, 0, 8);
    } else if (next) {
        /* The extra list page is itself the next free page. */
        id = next;
        if (is_root(&header, id))
            return fail(EIO);

        if (!read_list(ops, fd, npages, id, buf))
            return failure;
    } else {
        off_t end;
        if (__builtin_mul_overflow(npages + 1, ISAM_IDX_PAGE_SIZE, &end))
            return fail(EOVERFLOW);

        id = npages;
    }

    if (id != npages &&
        !isam_io_write_exact(ops, fd, page_offset(ISAM_PAGE_TOP), buf, sizeof buf))
        return failure;

    memset(buf, 0, sizeof buf);
    if (!isam_io_write_exact(ops, fd, page_offset(id), buf, sizeof buf))
        return failure;

    *out_id = id;
    return success;
}

status_t isam_idx_page_release(const struct isam_io_ops *ops, int fd,
    uint64_t id)
{
    assert(ops != NULL);
    assert(fd >= 0);
    assert(id > 0);

    struct isam_idx_header header;
    uint64_t npages;
    if (!isam_idx_read_metadata(ops, fd, &header, &npages))
        return failure;

    if (id < ISAM_FIRST_DYNAMIC || id >= npages || is_root(&header, id))
        return fail(EIO);

    unsigned char page[ISAM_IDX_PAGE_SIZE];
    if (!isam_io_read_exact(ops, fd, page_offset(id), page, 4))
        return failure;

    uint64_t type = isam_decode_uint(page, 4);
    if (type == ISAM_LIST || type == ISAM_LISTED)
        return fail(EIO);

    unsigned char buf[ISAM_IDX_PAGE_SIZE];
    if (!read_list(ops, fd, npages, ISAM_PAGE_TOP, buf))
        return failure;

    uint64_t count = isam_decode_uint(buf + COUNT, 4);
    uint64_t next = isam_decode_uint(buf + NEXT, 8);
    if (next == id)
        return fail(EIO);

    for (size_t i = 0; i < count; i++) {
        if (isam_decode_uint(buf + IDS + i * 8, 8) == id)
            return fail(EIO);
    }

    if (count == CAPACITY) {
        /* Moving the whole group preserves (next, slot) on every marker. */
        if (!isam_io_write_exact(ops, fd, page_offset(id), buf, sizeof buf))
            return failure;

        memset(buf, 0, sizeof buf);
        isam_encode_uint(buf, 4, ISAM_LIST);
        isam_encode_uint(buf + NEXT, 8, id);
    } else {
        memset(page, 0, sizeof page);
        isam_encode_uint(page, 4, ISAM_LISTED);
        isam_encode_uint(page + COUNT, 4, count);
        isam_encode_uint(page + NEXT, 8, next);
        if (!isam_io_write_exact(ops, fd, page_offset(id), page, sizeof page))
            return failure;

        isam_encode_uint(buf + IDS + count * 8, 8, id);
        isam_encode_uint(buf + COUNT, 4, count + 1);
    }

    return isam_io_write_exact(ops, fd, page_offset(ISAM_PAGE_TOP), buf, sizeof buf);
}

static status_t read_records(const struct isam_io_ops *ops, int fd,
    uint64_t npages, uint64_t id,
    uint64_t nslots, unsigned char *buf)
{
    assert(ops != NULL && fd >= 0);
    assert(buf != NULL);
    assert(id > 0 && id < npages);

    if (!isam_io_read_exact(ops, fd, page_offset(id), buf, ISAM_IDX_PAGE_SIZE))
        return failure;

    uint64_t count = isam_decode_uint(buf + COUNT, 4);
    uint64_t next = isam_decode_uint(buf + NEXT, 8);
    if (isam_decode_uint(buf, 4) != ISAM_RECORDS ||
        count > CAPACITY || count > nslots || (!count && next) ||
        (id != ISAM_RECORD_TOP && count != CAPACITY) ||
        !valid_link(id, next, npages))
        return fail(EIO);

    for (size_t i = 0; i < CAPACITY; i++) {
        uint64_t entry = isam_decode_uint(buf + IDS + i * 8, 8);
        if (i < count ? (entry == 0 || entry > nslots) : entry != 0)
            return fail(EIO);
    }

    return success;
}

static status_t check_absent(const unsigned char *buf, uint64_t count,
    uint64_t id)
{
    assert(buf != NULL);
    assert(count <= CAPACITY);
    assert(id > 0);

    for (size_t i = 0; i < count; i++) {
        if (isam_decode_uint(buf + IDS + i * 8, 8) == id)
            return fail(EIO);
    }

    return success;
}


status_t isam_idx_record_push(const struct isam_io_ops *ops, int fd,
    uint64_t nslots, uint64_t id)
{
    assert(ops != NULL);
    assert(fd >= 0);
    assert(id > 0 && id <= nslots);

    uint64_t npages;
    if (!isam_idx_page_count(ops, fd, &npages))
        return failure;

    unsigned char buf[ISAM_IDX_PAGE_SIZE];
    if (!read_records(ops, fd, npages, ISAM_RECORD_TOP, nslots, buf))
        return failure;

    uint64_t count = isam_decode_uint(buf + COUNT, 4);
    if (!check_absent(buf, count, id))
        return failure;

    if (count == CAPACITY) {
        uint64_t page;
        if (!isam_idx_page_alloc(ops, fd, &page))
            return failure;

        if (page == isam_decode_uint(buf + NEXT, 8))
            return fail(EIO);

        if (!isam_io_write_exact(ops, fd, page_offset(page), buf, sizeof buf))
            return failure;

        memset(buf, 0, sizeof buf);
        isam_encode_uint(buf, 4, ISAM_RECORDS);
        isam_encode_uint(buf + NEXT, 8, page);
        count = 0;
    }

    isam_encode_uint(buf + IDS + count * 8, 8, id);
    isam_encode_uint(buf + COUNT, 4, count + 1);
    return isam_io_write_exact(ops, fd, page_offset(ISAM_RECORD_TOP), buf, sizeof buf);
}

static status_t read_top(const struct isam_io_ops *ops, int fd,
    uint64_t nslots, uint64_t *out_id, int remove)
{
    assert(ops != NULL);
    assert(fd >= 0);
    assert(out_id != NULL);
    assert(remove == 0 || remove == 1);

    uint64_t npages;
    if (!isam_idx_page_count(ops, fd, &npages))
        return failure;

    unsigned char buf[ISAM_IDX_PAGE_SIZE];
    if (!read_records(ops, fd, npages, ISAM_RECORD_TOP, nslots, buf))
        return failure;

    uint64_t count = isam_decode_uint(buf + COUNT, 4);
    if (!count) {
        *out_id = 0;
        return success;
    }

    unsigned char *entry = buf + IDS + (count - 1) * 8;
    uint64_t id = isam_decode_uint(entry, 8);
    if (!remove) {
        *out_id = id;
        return success;
    }

    uint64_t next = isam_decode_uint(buf + NEXT, 8);
    bool promote = count == 1 && next != 0;
    if (promote) {
        if (!read_records(ops, fd, npages, next, nslots, buf) ||
            !check_absent(buf, CAPACITY, id))
            return failure;
    } else {
        if (!check_absent(buf, count - 1, id))
            return failure;

        memset(entry, 0, 8);
        isam_encode_uint(buf + COUNT, 4, count - 1);
    }

    if (!isam_io_write_exact(ops, fd, page_offset(ISAM_RECORD_TOP), buf, sizeof buf))
        return failure;

    if (promote && !isam_idx_page_release(ops, fd, next))
        return failure;

    *out_id = id;
    return success;
}

status_t isam_idx_record_peek(const struct isam_io_ops *ops, int fd,
    uint64_t nslots, uint64_t *out_id)
{
    assert(ops != NULL && fd >= 0 && out_id != NULL);

    return read_top(ops, fd, nslots, out_id, 0);
}

status_t isam_idx_record_pop(const struct isam_io_ops *ops, int fd,
    uint64_t nslots, uint64_t *out_id)
{
    assert(ops != NULL && fd >= 0 && out_id != NULL);

    return read_top(ops, fd, nslots, out_id, 1);
}

/* All lists and trees share one set of page IDs. A second visit is either
 * a cycle or a page with more than one owner.
 */
static status_t walk_pages(const struct isam_io_ops *ops, int fd, int dat_fd,
    const struct isam_schema *schema,
    const struct isam_idx_header *header, uint64_t npages, uint64_t nslots,
    struct isam_bitset *records, struct isam_bitset *pages,
    struct isam_check_error *error)
{
    assert(ops != NULL && fd >= 0 && header != NULL && npages > 0);
    assert(schema != NULL && records != NULL && pages != NULL && error != NULL);

    unsigned char buf[ISAM_IDX_PAGE_SIZE];
    uint64_t nfree = 0;
    uint64_t id = ISAM_RECORD_TOP;
    while (id != 0) {
        error->page = id;
        error->reason = "repeated record-list page";
        if (!isam_bitset_mark(pages, id))
            return failure;

        error->reason = "invalid record-list page or link";
        if (!read_records(ops, fd, npages, id, nslots, buf))
            return failure;

        uint64_t count = isam_decode_uint(buf + COUNT, 4);
        for (size_t i = 0; i < count; i++) {
            error->record = isam_decode_uint(buf + IDS + i * 8, 8);
            error->reason = "duplicate free record";
            if (!isam_bitset_mark(records, error->record))
                return failure;

            nfree++;
        }

        error->record = 0;
        id = isam_decode_uint(buf + NEXT, 8);
    }

    id = ISAM_PAGE_TOP;
    while (id != 0) {
        error->page = id;
        error->reason = "repeated free-list page";
        if (!isam_bitset_mark(pages, id))
            return failure;

        error->reason = "invalid free-list page or link";
        if (!read_list(ops, fd, npages, id, buf))
            return failure;

        uint64_t count = isam_decode_uint(buf + COUNT, 4);
        uint64_t next = isam_decode_uint(buf + NEXT, 8);
        for (size_t i = 0; i < count; i++) {
            uint64_t entry = isam_decode_uint(buf + IDS + i * 8, 8);
            error->page = entry;
            error->reason = "duplicate free page";
            if (!isam_bitset_mark(pages, entry))
                return failure;

            error->reason = "invalid free page marker, slot or link";
            if (!check_marker(ops, fd, entry, next, i))
                return failure;
        }

        id = next;
    }

    /* Each free ID was marked once. check_slots verifies the list
     * against the data file before the pair can pass. */
    assert(nfree <= nslots);

    for (uint32_t index = 1; index <= ISAM_MAX_INDEXES; index++) {
        uint64_t root = header->roots[index - 1];
        bool defined = isam_schema_get_index(schema, index) != NULL;
        error->page = root;
        error->reason = "root inconsistent with schema or record count";
        if ((root != 0) != (defined && nfree < nslots))
            return fail(EIO);

        if (!root)
            continue;

        struct isam_tree tree = {ops, fd, schema, index, npages, root};
        error->reason = "check tree and record keys at root";
        if (!isam_tree_check_data(&tree, nslots, pages, dat_fd, nslots - nfree))
            return failure;
    }

    for (id = 1; id < npages; id++) {
        if (!isam_bitset_has(pages, id)) {
            error->page = id;
            error->reason = "unreferenced index page";
            return fail(EIO);
        }
    }

    return success;
}

status_t isam_check_pages(const struct isam_io_ops *ops, int fd, int dat_fd,
    const struct isam_schema *schema,
    const struct isam_idx_header *header, uint64_t npages, uint64_t nslots,
    struct isam_bitset *records, struct isam_check_error *error)
{
    assert(ops != NULL && fd >= 0 && header != NULL && npages > 0);
    assert(schema != NULL && records != NULL && error != NULL);

    error->reason = "allocate page bitset";
    struct isam_bitset *pages = isam_bitset_new(npages - 1);
    if (pages == NULL)
        return failure;

    status_t result = walk_pages(ops, fd, dat_fd, schema, header, npages, nslots,
        records, pages, error);
    int cause = errno;
    isam_bitset_free(pages);
    if (!result)
        return fail(cause);

    return success;
}
