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

/* Lower a checked branch's non-final bound in index order.
 * sep borrows the new maximum and identifies the original child.
 * As for insert, omit the record ID for unique indexes.
 */
status_t isam_branch_lower(struct isam_node *p, const struct isam_index_def *def,
    size_t pos, struct isam_node_entry sep);

/* Remove child_id at pos from a checked branch. Use a separate output.
 * Removing the final child returns the new subtree maximum (borrowed,
 * without a child ID) if any children survive. Otherwise return a zero
 * entry. A childless branch has final_child zero and cannot be encoded.
 * Both operations leave all outputs unchanged on failure.
 */
status_t isam_branch_remove(struct isam_node *p, size_t pos, uint64_t child_id,
    struct isam_node_entry *out_max);

/* Insert and remove require a checked or newly initialized leaf.
 * Supply a full extracted key. Insert borrows its bytes.
 * Failure leaves p unchanged.
 */
status_t isam_leaf_insert(struct isam_node *p, const struct isam_index_def *def,
    const unsigned char *key, uint64_t record_id);
status_t isam_leaf_remove(struct isam_node *p, const struct isam_index_def *def,
    const unsigned char *key, uint64_t record_id);

/* Split a checked nonempty leaf including the new entry. The caller
 * decides when to split. Appending leaves p unchanged and puts just
 * the new entry in right. Both leaves borrow the original and new key
 * bytes. The last left entry supplies the separator. The nodes must
 * be distinct. Failure leaves both unchanged.
 */
status_t isam_leaf_split(struct isam_node *p, const struct isam_index_def *def,
    const unsigned char *key, uint64_t record_id, struct isam_node *right);

/* Borrowed inputs for one stable tree. npages includes the dictionary. */
enum isam_seek {
    ISAM_SEEK_EQ, ISAM_SEEK_GT, ISAM_SEEK_GE, ISAM_SEEK_LT, ISAM_SEEK_LE
};

struct isam_tree {
    const struct isam_io_ops *ops;
    int fd;
    const struct isam_schema *schema;
    uint32_t index_id;
    uint64_t npages;
    uint64_t root;
};

/* Read the current dictionary for one defined index under the pair lock. */
status_t isam_tree_read(const struct isam_io_ops *ops, int fd,
    const struct isam_schema *schema, uint32_t index_id, struct isam_tree *out);

struct isam_bitset;

/* Stable tree, defined index. Mark reachable pages in a shared set
 * for IDs 1..npages-1. Discard the set on failure. A zero root
 * has no pages. Check leaf IDs against physical slots only.
 */
status_t isam_tree_check(const struct isam_tree *p, uint64_t nslots,
    struct isam_bitset *pages);

/* With dat_fd >= 0, verify every leaf key and the live count. */
status_t isam_tree_check_data(const struct isam_tree *p, uint64_t nslots,
    struct isam_bitset *pages, int dat_fd, uint64_t live);

struct isam_path_entry {
    uint64_t page;
    size_t pos;
};

/* Private workspace for a stable tree. Index the path by node level.
 * Levels below splits need siblings. If splits == height, the
 * last promotion needs a new root. Discard workspace on start failure.
 */
struct isam_split {
    struct isam_path_entry path[UINT8_MAX + 1];
    const struct isam_tree *tree;
    size_t height;
    size_t splits;
    size_t level;
    bool sequential; /* The leaf decides for the entire path. */
    unsigned char key[240];
    uint64_t record_id;
    uint64_t new_child;
};

/* Descend once. If splits is zero, leaf receives the updated page.
 * Otherwise use isam_split_next() to produce the changed pages.
 */
status_t isam_insert_start(struct isam_split *p, const struct isam_tree *tree,
    const unsigned char *key, uint64_t record_id, unsigned char *leaf);

/* Emit one level into separate page buffers without writing the tree.
 * Supply a fresh page ID and right buffer for a split, zero and NULL
 * for the absorbing parent. On error discard the buffers. The level
 * advances only on success. After root split key, record_id and
 * new_child describe the promotion of the old root's left maximum.
 */
status_t isam_split_next(struct isam_split *p, uint64_t sibling,
    unsigned char *left, unsigned char *right);

/* Supply a complete extracted key. Leave out_record_id unchanged on
 * failure, including ENOENT. The caller verifies the live record.
 */
status_t isam_tree_lookup(const struct isam_tree *p, const unsigned char *key,
    enum isam_seek seek, uint64_t *out_record_id);

/* Optional match receives a full extracted key on success. A NULL
 * input selects the first entry for GE or the last for LE. A prefix
 * changes comparisons only. Decode and return complete keys. */
status_t isam_tree_select(const struct isam_tree *p, const unsigned char *key,
    enum isam_seek seek, const struct isam_index_def *prefix,
    unsigned char *match, uint64_t *out_record_id);

/* Insert one extracted key. Exclude all other access from dictionary
 * read through publication. Discard old tree snapshots afterwards.
 * A failed mutation can require repair. No sync or rollback.
 */
status_t isam_tree_insert(const struct isam_io_ops *ops, int fd,
    const struct isam_schema *schema, uint32_t index_id,
    const unsigned char *key, uint64_t record_id);

/* Same exclusion and failure rules as insert. Remove the exact pair.
 * A missing pair returns ENOENT. Publish a contracted root or zero
 * for an empty tree before releasing any detached pages.
 */
status_t isam_tree_remove(const struct isam_io_ops *ops, int fd,
    const struct isam_schema *schema, uint32_t index_id,
    const unsigned char *key, uint64_t record_id);

#endif
