#ifndef ISAM_NODE_H
#define ISAM_NODE_H

#include "isam_idx.h"

struct isam_node_entry {
    const unsigned char *key;
    uint64_t record_id;
    uint64_t child_id;
};

/* BTREE-1. The shortest entry is one key byte and one ID. */
struct isam_node {
    size_t count;
    uint8_t level;
    uint64_t final_child;
    struct isam_node_entry entries[(ISAM_IDX_PAGE_SIZE - 16) / 9];
};

/* Use a defined schema index. Supply zero for absent ID fields.
 * Encode reads count entries unless the count exceeds page capacity.
 * Decode borrows its keys from src. Keep src alive and unchanged.
 * Input and output must not overlap. Failure leaves output unchanged.
 */
status_t isam_node_encode(const struct isam_schema *schema, uint32_t id,
    const struct isam_node *p, unsigned char *dest, size_t len);
status_t isam_node_decode(const struct isam_schema *schema, uint32_t id,
    const unsigned char *src, size_t len, struct isam_node *out);

#endif
