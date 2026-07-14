#include "storage/BufferPool.h"
#include <stdexcept>
#include <cstring>
#include <limits>

BufferPool::BufferPool(DiskManager& disk) : disk_(disk) {
    for (size_t i = 0; i < BUFFER_POOL_SIZE; ++i)
        lru_.push_back(i);
}

size_t BufferPool::findEvictable() {
    for (auto it = lru_.rbegin(); it != lru_.rend(); ++it) {
        if (frames_[*it].pin_count == 0) return *it;
    }
    return std::numeric_limits<size_t>::max();
}

Page* BufferPool::fetchPage(PageId id) {
    auto it = page_table_.find(id);
    if (it != page_table_.end()) {
        size_t frame = it->second;
        // Move to front (most recently used).
        lru_.remove(frame);
        lru_.push_front(frame);
        frames_[frame].pin_count++;
        return &frames_[frame];
    }

    size_t frame = findEvictable();
    if (frame == std::numeric_limits<size_t>::max())
        throw std::runtime_error("BufferPool: all frames pinned, cannot evict");

    Page& pg = frames_[frame];
    if (pg.is_dirty && pg.page_id != INVALID_PAGE) {
        disk_.writePage(pg);
        pg.is_dirty = false;
    }
    if (pg.page_id != INVALID_PAGE)
        page_table_.erase(pg.page_id);

    disk_.readPage(id, pg);
    pg.pin_count = 1;
    page_table_[id] = frame;
    lru_.remove(frame);
    lru_.push_front(frame);
    return &pg;
}

void BufferPool::unpinPage(PageId id, bool dirty) {
    auto it = page_table_.find(id);
    if (it == page_table_.end()) return;
    Page& pg = frames_[it->second];
    if (pg.pin_count > 0) pg.pin_count--;
    if (dirty) pg.is_dirty = true;
}

Page* BufferPool::newPage(PageId& out_id, PageType type) {
    PageId id = disk_.allocatePage();
    out_id = id;

    size_t frame = findEvictable();
    if (frame == std::numeric_limits<size_t>::max())
        throw std::runtime_error("BufferPool: all frames pinned");

    Page& pg = frames_[frame];
    if (pg.is_dirty && pg.page_id != INVALID_PAGE) {
        disk_.writePage(pg);
    }
    if (pg.page_id != INVALID_PAGE)
        page_table_.erase(pg.page_id);

    pg.reset(id, type);
    pg.pin_count = 1;
    pg.is_dirty  = true;

    page_table_[id] = frame;
    lru_.remove(frame);
    lru_.push_front(frame);
    return &pg;
}

void BufferPool::flushAll() {
    for (auto& pg : frames_) {
        if (pg.is_dirty && pg.page_id != INVALID_PAGE) {
            disk_.writePage(pg);
            pg.is_dirty = false;
        }
    }
}
