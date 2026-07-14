#pragma once
#include "BufferPool.h"
#include "common/Types.h"
#include <functional>
#include <optional>
#include <vector>
#include <cstddef>

// Page-based B+ tree.
//
// Keys are int64_t (primary key or rowid).
// Values are fixed-size byte arrays of `value_size` bytes.
//
// Internal node body layout (after PageHeader):
//   [PageId child[0]] [int64_t key[0]] [PageId child[1]] ... [int64_t key[N-1]] [PageId child[N]]
//   Capacity: BTREE_INT_ORDER keys, BTREE_INT_ORDER+1 children.
//
// Leaf node body layout:
//   [int64_t key[0]] [uint8_t val[value_size]] ... repeated up to leaf_cap_ entries
//   Leaves are linked via PageHeader::next / prev.

class BPlusTree {
public:
    // root_page: INVALID_PAGE means the tree is empty (caller passes in the
    //            stored root and receives updates through root_page_out).
    BPlusTree(BufferPool& pool, size_t value_size, PageId& root_ref);

    // Returns false if key already exists.
    bool insert(int64_t key, const uint8_t* value);

    // Returns false if key not found.
    bool remove(int64_t key);

    // Copies value into *out and returns true, or returns false if not found.
    bool search(int64_t key, uint8_t* out) const;

    // Calls cb(key, value_ptr) for every key in [lo, hi] (inclusive).
    void rangeScan(int64_t lo, int64_t hi,
                   const std::function<void(int64_t, const uint8_t*)>& cb) const;

    // Calls cb for every entry in the tree.
    void scanAll(const std::function<void(int64_t, const uint8_t*)>& cb) const;

private:
    BufferPool& pool_;
    size_t      value_size_;
    PageId&     root_;
    int         leaf_cap_;   // max key-value pairs per leaf
    int         int_cap_;    // max keys per internal node

    // ── Internal helpers ──────────────────────────────────────────────────────
    struct SplitResult { int64_t pushed_key; PageId right_page; };

    PageId findLeaf(int64_t key) const;

    // Returns split info if the leaf overflowed; nullopt otherwise.
    std::optional<SplitResult> insertIntoLeaf(PageId leaf_id, int64_t key, const uint8_t* value);
    std::optional<SplitResult> insertIntoInternal(PageId node_id, int64_t key, PageId right_child);

    void splitLeaf(PageId left_id, SplitResult& out);
    void splitInternal(PageId left_id, SplitResult& out);

    void removeFromLeaf(Page& leaf, int idx);
    void mergeOrRedistribute(PageId leaf_id);

    // ── Page body accessors ───────────────────────────────────────────────────
    // Internal node: children are PageId, keys are int64_t, interleaved.
    // Layout: [child0 | key0 | child1 | key1 | ... | keyN-1 | childN]
    static constexpr size_t INT_CHILD_SIZE = sizeof(PageId);
    static constexpr size_t INT_KEY_SIZE   = sizeof(int64_t);
    static constexpr size_t INT_ENTRY_SIZE = INT_CHILD_SIZE + INT_KEY_SIZE; // 12 bytes per key slot

    PageId  intChild(const Page& p, int i) const;
    int64_t intKey  (const Page& p, int i) const;
    void    setIntChild(Page& p, int i, PageId  v);
    void    setIntKey  (Page& p, int i, int64_t v);

    // Leaf node accessors
    int64_t leafKey(const Page& p, int i) const;
    const uint8_t* leafVal(const Page& p, int i) const;
    uint8_t*       leafVal(Page& p, int i);
    void    setLeafKey(Page& p, int i, int64_t k);

    // Binary search: returns index of first key >= target.
    int lowerBound(const Page& p, int64_t target) const;
};
