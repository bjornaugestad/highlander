#ifndef ISAM_BITSET_H
#define ISAM_BITSET_H

#include "isam.h"

struct isam_bitset;

/* IDs are 1..count. An empty set is valid. */
struct isam_bitset *isam_bitset_new(uint64_t count);
void isam_bitset_free(struct isam_bitset *p);

/* Disk IDs are checked before indexing. Invalid or repeated IDs
 * fail with EIO. The membership query requires an in-range ID.
 */
status_t isam_bitset_mark(struct isam_bitset *p, uint64_t id);
int isam_bitset_has(const struct isam_bitset *p, uint64_t id);

#endif
