#pragma once
#include <cstddef>

static constexpr size_t   PAGE_SIZE        = 4096;
static constexpr size_t   BUFFER_POOL_SIZE = 64;    // pages in memory at once
static constexpr size_t   MAX_COL_NAME     = 32;
static constexpr size_t   MAX_TABLE_NAME   = 64;
static constexpr size_t   MAX_TEXT_LEN     = 128;   // fixed storage width for TEXT columns
static constexpr size_t   MAX_COLUMNS      = 16;
static constexpr int      BTREE_LEAF_ORDER = 32;    // max keys per leaf (tuned per schema at runtime)
static constexpr int      BTREE_INT_ORDER  = 170;   // max keys per internal node
