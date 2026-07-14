#pragma once
#include "common/Types.h"
#include <vector>
#include <string>
#include <cstdint>

enum class LogType : uint8_t {
    BEGIN   = 1,
    INSERT  = 2,
    DELETE  = 3,
    UPDATE  = 4,
    COMMIT  = 5,
    ABORT   = 6,
};

struct LogRecord {
    Lsn     lsn     = 0;
    TxnId   txn_id  = INVALID_TXN;
    LogType type;

    // Only valid for INSERT / DELETE / UPDATE
    std::string table_name;
    int64_t     key = 0;
    std::vector<uint8_t> before;  // DELETE / UPDATE: old row bytes
    std::vector<uint8_t> after;   // INSERT / UPDATE: new row bytes
};
