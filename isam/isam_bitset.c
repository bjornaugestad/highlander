#include "isam_bitset.h"
#include <limits.h>
#include <stdlib.h>

struct isam_bitset {
    uint64_t count;
    unsigned char bits[];
};

struct isam_bitset *isam_bitset_new(uint64_t count)
{
    uint64_t bytes = count / CHAR_BIT + (count % CHAR_BIT != 0);
    size_t size;
    if (__builtin_add_overflow(sizeof(struct isam_bitset), bytes, &size)) {
        errno = EOVERFLOW;
        return NULL;
    }

    struct isam_bitset *p = calloc(1, size);
    if (p == NULL)
        return NULL;

    p->count = count;
    return p;
}

void isam_bitset_free(struct isam_bitset *p)
{
    assert(p != NULL);

    free(p);
}

int isam_bitset_has(const struct isam_bitset *p, uint64_t id)
{
    assert(p != NULL);
    assert(id > 0 && id <= p->count);

    uint64_t bit = id - 1;
    return (p->bits[bit / CHAR_BIT] & (1u << (bit % CHAR_BIT))) != 0;
}

status_t isam_bitset_mark(struct isam_bitset *p, uint64_t id)
{
    assert(p != NULL);

    if (id == 0 || id > p->count || isam_bitset_has(p, id))
        return fail(EIO);

    uint64_t bit = id - 1;
    p->bits[bit / CHAR_BIT] |= (unsigned char)(1u << (bit % CHAR_BIT));
    return success;
}
