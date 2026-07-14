#pragma once
#include <cstdint>
#include <limits>

using PageId  = uint32_t;
using TxnId   = uint64_t;
using RowId   = int64_t;   // primary key / rowid (auto-assigned if no PK)
using Lsn     = uint64_t;  // log sequence number

static constexpr PageId  INVALID_PAGE = std::numeric_limits<PageId>::max();
static constexpr TxnId   INVALID_TXN  = 0;
static constexpr RowId   INVALID_ROW  = std::numeric_limits<RowId>::min();
