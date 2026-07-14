#pragma once
#include "Page.h"
#include "DiskManager.h"
#include <array>
#include <list>
#include <unordered_map>

// LRU buffer pool.
// fetchPage pins the page and returns a pointer valid until unpinPage is called.
// Dirty pages are written back to disk on eviction.
class BufferPool {
public:
    explicit BufferPool(DiskManager& disk);

    // Returns a pinned page. Loads from disk if not in pool.
    Page* fetchPage(PageId id);

    // Decrements pin count. Pool may evict the page after this.
    void unpinPage(PageId id, bool dirty);

    // Allocates a fresh page on disk, brings it into the pool, returns it pinned.
    Page* newPage(PageId& out_id, PageType type);

    // Flushes all dirty pages to disk.
    void flushAll();

private:
    DiskManager& disk_;
    std::array<Page, BUFFER_POOL_SIZE> frames_;

    // LRU list: front = most recently used frame index, back = eviction candidate.
    std::list<size_t> lru_;
    std::unordered_map<PageId, size_t> page_table_;  // page_id -> frame index

    // Returns frame index to evict, or SIZE_MAX if all frames are pinned.
    size_t findEvictable();
};
