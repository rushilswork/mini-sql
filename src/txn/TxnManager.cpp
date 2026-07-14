#include "txn/TxnManager.h"

TxnManager::TxnManager(WalManager& wal) : wal_(wal) {}

Transaction* TxnManager::begin() {
    TxnId id = next_id_++;
    active_[id] = Transaction{id};

    LogRecord r;
    r.txn_id = id;
    r.type   = LogType::BEGIN;
    wal_.append(r);

    return &active_[id];
}

void TxnManager::commit(TxnId id) {
    auto it = active_.find(id);
    if (it == active_.end()) return;
    it->second.state = TxnState::COMMITTED;

    LogRecord r;
    r.txn_id = id;
    r.type   = LogType::COMMIT;
    wal_.append(r);

    active_.erase(it);
}

void TxnManager::abort(TxnId id, std::function<void(const UndoEntry&)> undo_fn) {
    auto it = active_.find(id);
    if (it == active_.end()) return;
    Transaction& txn = it->second;
    txn.state = TxnState::ABORTED;

    // Replay undo log in reverse order
    for (auto uit = txn.undo_log.rbegin(); uit != txn.undo_log.rend(); ++uit)
        undo_fn(*uit);

    LogRecord r;
    r.txn_id = id;
    r.type   = LogType::ABORT;
    wal_.append(r);

    active_.erase(it);
}

Transaction* TxnManager::get(TxnId id) {
    auto it = active_.find(id);
    return it == active_.end() ? nullptr : &it->second;
}
