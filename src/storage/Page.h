#pragma once
#include "common/Types.h"
#include "common/Config.h"
#include <array>
#include <cstdint>
#include <cstring>

enum class PageType : uint8_t {
    FREE     = 0,
    INTERNAL = 1,   // B+ tree internal node
    LEAF     = 2,   // B+ tree leaf node
    META     = 3,   // database header (page 0)
};

// Page header — sits at offset 0 of every page.
struct PageHeader {
    PageType page_type;
    uint8_t  padding[3];
    uint32_t num_keys;    // keys currently stored
    PageId   parent;      // parent page (INVALID_PAGE for root)
    PageId   next;        // next leaf in chain (LEAF only)
    PageId   prev;        // prev leaf in chain (LEAF only)
};
static constexpr size_t PAGE_HEADER_SIZE = sizeof(PageHeader);  // 20 bytes

// A page is a fixed-size byte buffer plus bookkeeping used by the buffer pool.
struct Page {
    std::array<uint8_t, PAGE_SIZE> data{};
    PageId   page_id  = INVALID_PAGE;
    bool     is_dirty = false;
    int      pin_count = 0;

    PageHeader* header() {
        return reinterpret_cast<PageHeader*>(data.data());
    }
    const PageHeader* header() const {
        return reinterpret_cast<const PageHeader*>(data.data());
    }

    // Pointer to the body (bytes after the header).
    uint8_t* body() { return data.data() + PAGE_HEADER_SIZE; }
    const uint8_t* body() const { return data.data() + PAGE_HEADER_SIZE; }

    static constexpr size_t BODY_SIZE = PAGE_SIZE - PAGE_HEADER_SIZE;

    void reset(PageId id, PageType type) {
        data.fill(0);
        page_id   = id;
        is_dirty  = false;
        pin_count = 0;
        header()->page_type = type;
        header()->num_keys  = 0;
        header()->parent    = INVALID_PAGE;
        header()->next      = INVALID_PAGE;
        header()->prev      = INVALID_PAGE;
    }
};
