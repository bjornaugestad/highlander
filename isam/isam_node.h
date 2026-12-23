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

/* Check strict order after structural decode and before use. */
status_t isam_node_check_order(const struct isam_node *p,
    const struct isam_index_def *def);

enum isam_bound {
    ISAM_BOUND_LOWER, /* First logical key >= target. */
    ISAM_BOUND_UPPER, /* First logical key > target. */
    ISAM_BOUND_PAIR   /* Inclusive, with ID on duplicate indexes. */
};

/* Route a full key in a checked internal node. Supply a nonzero
 * record ID for PAIR and zero for logical bounds. Failure leaves
 * out_child unchanged. A child ID does not establish a match.
 */
status_t isam_node_route(const struct isam_node *p,
    const struct isam_index_def *def, const unsigned char *key,
    enum isam_bound bound, uint64_t record_id, uint64_t *out_child);

/* Replace child pos of a checked internal node with two children.
 * sep describes the new left maximum and the original child page.
 * Supply zero record ID for unique indexes and a fresh new_child.
 * All keys are borrowed. Failure leaves all outputs unchanged.
 */
status_t isam_branch_insert(struct isam_node *p, const struct isam_index_def *def,
    size_t pos, struct isam_node_entry sep, uint64_t new_child);

/* As above, splitting a nonempty branch. Use distinct outputs.
 * The promoted maximum needs its parent-level child ID set by the caller.
 */
status_t isam_branch_split(struct isam_node *p, const struct isam_index_def *def,
    size_t pos, struct isam_node_entry sep, uint64_t new_child,
    struct isam_node *right, struct isam_node_entry *promoted);

/* Insert and remove require a checked or newly initialized leaf.
 * Supply a full extracted key. Insert borrows its bytes.
 * Failure leaves p unchanged.
 */
status_t isam_leaf_insert(struct isam_node *p, const struct isam_index_def *def,
    const unsigned char *key, uint64_t record_id);
status_t isam_leaf_remove(struct isam_node *p, const struct isam_index_def *def,
    const unsigned char *key, uint64_t record_id);

/* Split a checked nonempty leaf including the new entry. The caller
 * decides when to split. Both leaves borrow the original and new key
 * bytes. The last left entry supplies the separator. The nodes must
 * be distinct. Failure leaves both unchanged.
 */
status_t isam_leaf_split(struct isam_node *p, const struct isam_index_def *def,
    const unsigned char *key, uint64_t record_id, struct isam_node *right);

/* Borrowed inputs for one stable tree. npages includes the dictionary. */
struct isam_tree {
    const struct isam_io_ops *ops;
    int fd;
    const struct isam_schema *schema;
    uint32_t index_id;
    uint64_t npages;
    uint64_t root;
};

/* Supply a complete extracted key. Leave out_record_id unchanged on
 * failure, including ENOENT. The caller verifies the live record.
 */
status_t isam_tree_lookup(const struct isam_tree *p, const unsigned char *key,
    enum isam_seek seek, uint64_t *out_record_id);

/* Insert a full extracted key into an existing tree under exclusive
 * caller control. ENOTSUP for no root, EEXIST for a collision and
 * ENOSPC for a required split. A failed write may be partial.
 */
status_t isam_tree_insert(const struct isam_tree *p, const unsigned char *key,
    uint64_t record_id);

#endif
