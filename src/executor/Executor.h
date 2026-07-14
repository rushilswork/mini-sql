#pragma once
#include "catalog/Catalog.h"
#include "storage/BufferPool.h"
#include "storage/BPlusTree.h"
#include "txn/TxnManager.h"
#include "wal/WalManager.h"
#include "parser/Ast.h"
#include <string>
#include <vector>
#include <functional>

struct ExecResult {
    bool        ok      = true;
    std::string message;               // error or status text
    std::vector<std::string> columns;  // for SELECT
    std::vector<std::vector<std::string>> rows;  // for SELECT
};

class Executor {
public:
    Executor(const std::string& db_dir);
    ~Executor();

    ExecResult execute(const Stmt& stmt);

    // WAL crash recovery — call once at startup before accepting commands.
    void recover();
    std::vector<std::string> getTableNames() { return catalog_.tableNames(); }

private:
    std::string   db_dir_;
    DiskManager   disk_;
    BufferPool    pool_;
    Catalog       catalog_;
    WalManager    wal_;
    TxnManager    txnmgr_;

    TxnId         active_txn_ = INVALID_TXN;

    // ── Statement handlers ────────────────────────────────────────────────────
    ExecResult execCreate  (const CreateTableStmt& s);
    ExecResult execDrop    (const DropTableStmt&   s);
    ExecResult execInsert  (const InsertStmt&       s);
    ExecResult execSelect  (const SelectStmt&       s);
    ExecResult execUpdate  (const UpdateStmt&       s);
    ExecResult execDelete  (const DeleteStmt&       s);
    ExecResult execBegin   ();
    ExecResult execCommit  ();
    ExecResult execRollback();

    // ── Helpers ───────────────────────────────────────────────────────────────
    BPlusTree openTree(Schema& schema);

    // Convert raw string literal to Value according to column type.
    Value parseValue(const std::string& raw, const Column& col) const;

    // Evaluate a WHERE condition against a deserialized row.
    bool evalCondition(const Condition& cond, const Row& row, const Schema& schema) const;

    // Format a Value as a printable string.
    static std::string fmtValue(const Value& v);

    // Get or create auto-increment rowid.
    int64_t allocRowId(Schema& schema);
};
