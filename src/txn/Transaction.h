#pragma once
#include "common/Types.h"
#include "wal/LogRecord.h"
#include <string>
#include <vector>

enum class TxnState { ACTIVE, COMMITTED, ABORTED };

struct UndoEntry {
    LogType     op;          // INSERT or DELETE (what to reverse)
    std::string table_name;
    int64_t     key;
    std::vector<uint8_t> data;  // row bytes to re-insert on abort
};

struct Transaction {
    TxnId    id;
    TxnState state = TxnState::ACTIVE;
    std::vector<UndoEntry> undo_log;
};
