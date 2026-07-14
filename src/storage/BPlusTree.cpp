#include "storage/BPlusTree.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <limits>

// ── Constructor ───────────────────────────────────────────────────────────────

BPlusTree::BPlusTree(BufferPool& pool, size_t value_size, PageId& root_ref)
    : pool_(pool), value_size_(value_size), root_(root_ref) {
    leaf_cap_ = static_cast<int>(Page::BODY_SIZE / (8 + value_size));
    int_cap_  = static_cast<int>((Page::BODY_SIZE - INT_CHILD_SIZE) / INT_ENTRY_SIZE);
    if (leaf_cap_ < 2)
        throw std::runtime_error("BPlusTree: row size too large for a single page");
}

// ── Leaf body accessors ───────────────────────────────────────────────────────
// Layout: [key(8)][val(value_size_)] repeated

int64_t BPlusTree::leafKey(const Page& p, int i) const {
    int64_t v;
    std::memcpy(&v, p.body() + i * (8 + value_size_), 8);
    return v;
}
void BPlusTree::setLeafKey(Page& p, int i, int64_t k) {
    std::memcpy(p.body() + i * (8 + value_size_), &k, 8);
}
const uint8_t* BPlusTree::leafVal(const Page& p, int i) const {
    return p.body() + i * (8 + value_size_) + 8;
}
uint8_t* BPlusTree::leafVal(Page& p, int i) {
    return p.body() + i * (8 + value_size_) + 8;
}

// ── Internal node body accessors ──────────────────────────────────────────────
// Layout: [child(4)][key(8)] repeated, then one trailing [child(4)]
// child[i] at offset i*12, key[i] at offset i*12+4

PageId BPlusTree::intChild(const Page& p, int i) const {
    PageId v;
    std::memcpy(&v, p.body() + i * INT_ENTRY_SIZE, INT_CHILD_SIZE);
    return v;
}
void BPlusTree::setIntChild(Page& p, int i, PageId v) {
    std::memcpy(p.body() + i * INT_ENTRY_SIZE, &v, INT_CHILD_SIZE);
}
int64_t BPlusTree::intKey(const Page& p, int i) const {
    int64_t v;
    std::memcpy(&v, p.body() + i * INT_ENTRY_SIZE + INT_CHILD_SIZE, INT_KEY_SIZE);
    return v;
}
void BPlusTree::setIntKey(Page& p, int i, int64_t v) {
    std::memcpy(p.body() + i * INT_ENTRY_SIZE + INT_CHILD_SIZE, &v, INT_KEY_SIZE);
}

// ── Binary search ─────────────────────────────────────────────────────────────

int BPlusTree::lowerBound(const Page& p, int64_t target) const {
    int n = static_cast<int>(p.header()->num_keys);
    if (p.header()->page_type == PageType::LEAF) {
        int lo = 0, hi = n;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (leafKey(p, mid) < target) lo = mid + 1;
            else hi = mid;
        }
        return lo;
    } else {
        int lo = 0, hi = n;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (intKey(p, mid) < target) lo = mid + 1;
            else hi = mid;
        }
        return lo;
    }
}

// ── Search ────────────────────────────────────────────────────────────────────

bool BPlusTree::search(int64_t key, uint8_t* out) const {
    if (root_ == INVALID_PAGE) return false;
    PageId cur = root_;
    while (true) {
        Page* pg = pool_.fetchPage(cur);
        if (pg->header()->page_type == PageType::LEAF) {
            int n = static_cast<int>(pg->header()->num_keys);
            int i = lowerBound(*pg, key);
            bool found = (i < n && leafKey(*pg, i) == key);
            if (found && out) std::memcpy(out, leafVal(*pg, i), value_size_);
            pool_.unpinPage(cur, false);
            return found;
        }
        // Internal: descend to appropriate child
        int n = static_cast<int>(pg->header()->num_keys);
        int i = lowerBound(*pg, key);
        // if key == intKey[i], go to child[i+1]; else child[i]
        if (i < n && intKey(*pg, i) == key) ++i;
        PageId child = intChild(*pg, i);
        pool_.unpinPage(cur, false);
        cur = child;
    }
}

// ── Scan ─────────────────────────────────────────────────────────────────────

void BPlusTree::scanAll(const std::function<void(int64_t, const uint8_t*)>& cb) const {
    rangeScan(std::numeric_limits<int64_t>::min(),
              std::numeric_limits<int64_t>::max(), cb);
}

void BPlusTree::rangeScan(int64_t lo, int64_t hi,
                           const std::function<void(int64_t, const uint8_t*)>& cb) const {
    if (root_ == INVALID_PAGE) return;

    // Walk to leftmost leaf
    PageId cur = root_;
    while (true) {
        Page* pg = pool_.fetchPage(cur);
        if (pg->header()->page_type == PageType::LEAF) {
            pool_.unpinPage(cur, false);
            break;
        }
        PageId child = intChild(*pg, 0);
        pool_.unpinPage(cur, false);
        cur = child;
    }

    // Traverse leaf chain
    while (cur != INVALID_PAGE) {
        Page* pg = pool_.fetchPage(cur);
        int n = static_cast<int>(pg->header()->num_keys);
        PageId nxt = pg->header()->next;
        for (int i = 0; i < n; ++i) {
            int64_t k = leafKey(*pg, i);
            if (k > hi) { pool_.unpinPage(cur, false); return; }
            if (k >= lo) cb(k, leafVal(*pg, i));
        }
        pool_.unpinPage(cur, false);
        cur = nxt;
    }
}

// ── Insert ────────────────────────────────────────────────────────────────────

bool BPlusTree::insert(int64_t key, const uint8_t* value) {
    if (search(key, nullptr)) return false;  // duplicate

    if (root_ == INVALID_PAGE) {
        PageId id;
        Page* pg = pool_.newPage(id, PageType::LEAF);
        setLeafKey(*pg, 0, key);
        std::memcpy(leafVal(*pg, 0), value, value_size_);
        pg->header()->num_keys = 1;
        pool_.unpinPage(id, true);
        root_ = id;
        return true;
    }

    auto split = insertIntoLeaf(root_, key, value);
    if (!split) return true;

    // Root split — create new root
    PageId new_root_id;
    Page* new_root = pool_.newPage(new_root_id, PageType::INTERNAL);
    new_root->header()->num_keys = 1;
    setIntChild(*new_root, 0, root_);
    setIntKey  (*new_root, 0, split->pushed_key);
    setIntChild(*new_root, 1, split->right_page);
    pool_.unpinPage(new_root_id, true);
    root_ = new_root_id;
    return true;
}

std::optional<BPlusTree::SplitResult>
BPlusTree::insertIntoLeaf(PageId node_id, int64_t key, const uint8_t* value) {
    Page* pg = pool_.fetchPage(node_id);

    if (pg->header()->page_type == PageType::INTERNAL) {
        int n = static_cast<int>(pg->header()->num_keys);
        int i = lowerBound(*pg, key);
        if (i < n && intKey(*pg, i) == key) ++i;
        PageId child = intChild(*pg, i);
        pool_.unpinPage(node_id, false);

        auto child_split = insertIntoLeaf(child, key, value);
        if (!child_split) return std::nullopt;
        return insertIntoInternal(node_id, child_split->pushed_key, child_split->right_page);
    }

    // Leaf
    int n = static_cast<int>(pg->header()->num_keys);
    int pos = lowerBound(*pg, key);
    size_t entry_sz = 8 + value_size_;

    if (pos < n)
        std::memmove(pg->body() + (pos + 1) * entry_sz,
                     pg->body() + pos * entry_sz,
                     (n - pos) * entry_sz);
    setLeafKey(*pg, pos, key);
    std::memcpy(leafVal(*pg, pos), value, value_size_);
    pg->header()->num_keys = n + 1;

    if (n + 1 <= leaf_cap_) {
        pool_.unpinPage(node_id, true);
        return std::nullopt;
    }

    SplitResult sr;
    splitLeaf(node_id, sr);
    return sr;
}

void BPlusTree::splitLeaf(PageId left_id, SplitResult& out) {
    Page* left = pool_.fetchPage(left_id);
    int n  = static_cast<int>(left->header()->num_keys);
    int mid = n / 2;
    size_t entry_sz = 8 + value_size_;

    PageId right_id;
    Page* right = pool_.newPage(right_id, PageType::LEAF);

    int right_n = n - mid;
    std::memcpy(right->body(), left->body() + mid * entry_sz, right_n * entry_sz);
    right->header()->num_keys = right_n;
    right->header()->prev     = left_id;
    right->header()->next     = left->header()->next;
    left->header()->next      = right_id;
    left->header()->num_keys  = mid;

    out.pushed_key = leafKey(*right, 0);
    out.right_page = right_id;

    pool_.unpinPage(right_id, true);
    pool_.unpinPage(left_id,  true);
}

std::optional<BPlusTree::SplitResult>
BPlusTree::insertIntoInternal(PageId node_id, int64_t key, PageId right_child) {
    Page* pg = pool_.fetchPage(node_id);
    int n = static_cast<int>(pg->header()->num_keys);

    int pos = lowerBound(*pg, key);
    for (int i = n; i > pos; --i) {
        setIntKey  (*pg, i,     intKey  (*pg, i - 1));
        setIntChild(*pg, i + 1, intChild(*pg, i));
    }
    setIntKey  (*pg, pos,     key);
    setIntChild(*pg, pos + 1, right_child);
    pg->header()->num_keys = n + 1;

    if (n + 1 <= int_cap_) {
        pool_.unpinPage(node_id, true);
        return std::nullopt;
    }

    SplitResult sr;
    splitInternal(node_id, sr);
    return sr;
}

void BPlusTree::splitInternal(PageId left_id, SplitResult& out) {
    Page* left = pool_.fetchPage(left_id);
    int n   = static_cast<int>(left->header()->num_keys);
    int mid = n / 2;

    int64_t pushed = intKey(*left, mid);

    PageId right_id;
    Page* right = pool_.newPage(right_id, PageType::INTERNAL);
    int right_n = n - mid - 1;

    for (int i = 0; i < right_n; ++i) {
        setIntKey  (*right, i,     intKey  (*left, mid + 1 + i));
        setIntChild(*right, i,     intChild(*left, mid + 1 + i));
    }
    setIntChild(*right, right_n, intChild(*left, n));
    right->header()->num_keys = right_n;
    left->header()->num_keys  = mid;

    out.pushed_key = pushed;
    out.right_page = right_id;

    pool_.unpinPage(right_id, true);
    pool_.unpinPage(left_id,  true);
}

// ── Remove (simplified: no rebalancing — mark deleted in-place) ───────────────

bool BPlusTree::remove(int64_t key) {
    if (root_ == INVALID_PAGE) return false;
    PageId cur = root_;
    while (true) {
        Page* pg = pool_.fetchPage(cur);
        if (pg->header()->page_type == PageType::LEAF) {
            int n = static_cast<int>(pg->header()->num_keys);
            int i = lowerBound(*pg, key);
            if (i >= n || leafKey(*pg, i) != key) {
                pool_.unpinPage(cur, false);
                return false;
            }
            removeFromLeaf(*pg, i);
            pool_.unpinPage(cur, true);
            return true;
        }
        int n = static_cast<int>(pg->header()->num_keys);
        int i = lowerBound(*pg, key);
        if (i < n && intKey(*pg, i) == key) ++i;
        PageId child = intChild(*pg, i);
        pool_.unpinPage(cur, false);
        cur = child;
    }
}

void BPlusTree::removeFromLeaf(Page& leaf, int idx) {
    int n = static_cast<int>(leaf.header()->num_keys);
    size_t entry_sz = 8 + value_size_;
    if (idx < n - 1)
        std::memmove(leaf.body() + idx * entry_sz,
                     leaf.body() + (idx + 1) * entry_sz,
                     (n - idx - 1) * entry_sz);
    leaf.header()->num_keys = n - 1;
}

void BPlusTree::mergeOrRedistribute(PageId) { /* placeholder for future rebalancing */ }
