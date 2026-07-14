#pragma once
#include "Transaction.h"
#include <functional>
#include "wal/WalManager.h"
#include <unordered_map>
#include <memory>

class TxnManager {
public:
    explicit TxnManager(WalManager& wal);

    Transaction* begin();
    void commit(TxnId id);
    void abort(TxnId id, std::function<void(const UndoEntry&)> undo_fn);

    Transaction* get(TxnId id);

private:
    WalManager& wal_;
    TxnId       next_id_ = 1;
    std::unordered_map<TxnId, Transaction> active_;
};
