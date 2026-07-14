#include "executor/Executor.h"
#include <filesystem>
#include <stdexcept>
#include <sstream>
#include <cstring>

namespace fs = std::filesystem;

// Creates db_dir before DiskManager tries to open files inside it.
static std::string ensureDir(const std::string& dir) {
    fs::create_directories(dir);
    return dir;
}

Executor::Executor(const std::string& db_dir)
    : db_dir_(ensureDir(db_dir))
    , disk_(db_dir_ + "/data.db")
    , pool_(disk_)
    , catalog_(db_dir_)
    , wal_(db_dir_)
    , txnmgr_(wal_) {}

Executor::~Executor() {
    if (active_txn_ != INVALID_TXN) execRollback();
    pool_.flushAll();
}

BPlusTree Executor::openTree(Schema& schema) {
    return BPlusTree(pool_, schema.rowSize(), schema.root_page);
}

int64_t Executor::allocRowId(Schema& schema) {
    return schema.next_rowid++;
}

// ── WAL crash recovery ────────────────────────────────────────────────────────

void Executor::recover() {
    auto records = wal_.readAll();
    std::unordered_map<TxnId, bool> committed;
    for (const auto& r : records)
        if (r.type == LogType::COMMIT) committed[r.txn_id] = true;

    for (const auto& r : records) {
        if (r.type != LogType::INSERT && r.type != LogType::DELETE) continue;
        Schema* schema = catalog_.getTable(r.table_name);
        if (!schema) continue;
        BPlusTree tree = openTree(*schema);
        bool is_committed = committed.count(r.txn_id) > 0;

        if (r.type == LogType::INSERT && is_committed)
            tree.insert(r.key, r.after.data());
        else if (r.type == LogType::INSERT && !is_committed)
            tree.remove(r.key);
        else if (r.type == LogType::DELETE && is_committed)
            tree.remove(r.key);
        else if (r.type == LogType::DELETE && !is_committed && !r.before.empty())
            tree.insert(r.key, r.before.data());
        catalog_.flush();
    }
    wal_.truncate();
}

// ── Value helpers ─────────────────────────────────────────────────────────────

Value Executor::parseValue(const std::string& raw, const Column& col) const {
    if (col.type == ColType::INT)   return Value{static_cast<int64_t>(std::stoll(raw))};
    if (col.type == ColType::FLOAT) return Value{std::stod(raw)};
    return Value{raw};
}

bool Executor::evalCondition(const Condition& cond, const Row& row,
                              const Schema& schema) const {
    int col_idx = -1;
    for (int i = 0; i < (int)schema.columns.size(); ++i) {
        if (schema.columns[i].name == cond.col) { col_idx = i; break; }
    }
    if (col_idx < 0) return false;

    const Value& lhs = row.values[col_idx];
    Value rhs = parseValue(cond.val, schema.columns[col_idx]);

    auto cmp = [](const Value& a, const Value& b) -> int {
        if (std::holds_alternative<int64_t>(a) && std::holds_alternative<int64_t>(b)) {
            auto av = std::get<int64_t>(a), bv = std::get<int64_t>(b);
            return (av < bv) ? -1 : (av > bv) ? 1 : 0;
        }
        if (std::holds_alternative<double>(a) && std::holds_alternative<double>(b)) {
            auto av = std::get<double>(a), bv = std::get<double>(b);
            return (av < bv) ? -1 : (av > bv) ? 1 : 0;
        }
        const auto& sa = std::get<std::string>(a);
        const auto& sb = std::get<std::string>(b);
        return (sa < sb) ? -1 : (sa > sb) ? 1 : 0;
    };

    int c = cmp(lhs, rhs);
    switch (cond.op) {
        case OpType::EQ:  return c == 0;
        case OpType::NEQ: return c != 0;
        case OpType::LT:  return c <  0;
        case OpType::GT:  return c >  0;
        case OpType::LEQ: return c <= 0;
        case OpType::GEQ: return c >= 0;
    }
    return false;
}

std::string Executor::fmtValue(const Value& v) {
    if (std::holds_alternative<int64_t>(v)) return std::to_string(std::get<int64_t>(v));
    if (std::holds_alternative<double>(v)) {
        std::ostringstream oss; oss << std::get<double>(v); return oss.str();
    }
    return std::get<std::string>(v);
}

// ── Statement dispatch ────────────────────────────────────────────────────────

ExecResult Executor::execute(const Stmt& stmt) {
    return std::visit([this](const auto& s) -> ExecResult {
        using T = std::decay_t<decltype(s)>;
        if      constexpr (std::is_same_v<T, CreateTableStmt>) return execCreate(s);
        else if constexpr (std::is_same_v<T, DropTableStmt>)   return execDrop(s);
        else if constexpr (std::is_same_v<T, InsertStmt>)      return execInsert(s);
        else if constexpr (std::is_same_v<T, SelectStmt>)      return execSelect(s);
        else if constexpr (std::is_same_v<T, UpdateStmt>)      return execUpdate(s);
        else if constexpr (std::is_same_v<T, DeleteStmt>)      return execDelete(s);
        else if constexpr (std::is_same_v<T, BeginStmt>)       return execBegin();
        else if constexpr (std::is_same_v<T, CommitStmt>)      return execCommit();
        else if constexpr (std::is_same_v<T, RollbackStmt>)    return execRollback();
        return ExecResult{false, "unknown statement"};
    }, stmt);
}

ExecResult Executor::execCreate(const CreateTableStmt& s) {
    Schema schema;
    std::strncpy(schema.name, s.table.c_str(), MAX_TABLE_NAME - 1);
    for (const auto& cd : s.columns) {
        Column col{};
        std::strncpy(col.name, cd.name.c_str(), MAX_COL_NAME - 1);
        if      (cd.type == "INT")   { col.type = ColType::INT;   col.size = 8; }
        else if (cd.type == "FLOAT") { col.type = ColType::FLOAT; col.size = 8; }
        else                         { col.type = ColType::TEXT;  col.size = MAX_TEXT_LEN; }
        col.primary_key = cd.primary_key;
        schema.columns.push_back(col);
    }
    if (!catalog_.createTable(schema))
        return ExecResult{false, "Table '" + s.table + "' already exists"};
    return ExecResult{true, "Table '" + s.table + "' created"};
}

ExecResult Executor::execDrop(const DropTableStmt& s) {
    if (!catalog_.dropTable(s.table))
        return ExecResult{false, "Table '" + s.table + "' not found"};
    return ExecResult{true, "Table '" + s.table + "' dropped"};
}

ExecResult Executor::execInsert(const InsertStmt& s) {
    Schema* schema = catalog_.getTable(s.table);
    if (!schema) return ExecResult{false, "Table '" + s.table + "' not found"};
    if (s.values.size() != schema->columns.size())
        return ExecResult{false, "Column count mismatch"};

    Row row;
    for (size_t i = 0; i < schema->columns.size(); ++i)
        row.values.push_back(parseValue(s.values[i], schema->columns[i]));

    int pk = schema->pkColumn();
    int64_t key = (pk >= 0) ? std::get<int64_t>(row.values[pk]) : allocRowId(*schema);

    std::vector<uint8_t> buf(schema->rowSize());
    schema->serialize(row, buf.data());

    BPlusTree tree = openTree(*schema);
    if (!tree.insert(key, buf.data()))
        return ExecResult{false, "Duplicate key " + std::to_string(key)};

    if (active_txn_ != INVALID_TXN) {
        LogRecord rec;
        rec.txn_id = active_txn_;
        rec.type   = LogType::INSERT;
        rec.table_name = s.table;
        rec.key    = key;
        rec.after  = buf;
        wal_.append(rec);
        txnmgr_.get(active_txn_)->undo_log.push_back({LogType::DELETE, s.table, key, {}});
    }
    catalog_.flush();
    return ExecResult{true, "1 row inserted"};
}

ExecResult Executor::execSelect(const SelectStmt& s) {
    Schema* schema = catalog_.getTable(s.table);
    if (!schema) return ExecResult{false, "Table '" + s.table + "' not found"};

    std::vector<int> col_idx;
    if (s.cols.empty()) {
        for (int i = 0; i < (int)schema->columns.size(); ++i) col_idx.push_back(i);
    } else {
        for (const auto& name : s.cols) {
            bool found = false;
            for (int i = 0; i < (int)schema->columns.size(); ++i) {
                if (schema->columns[i].name == name) { col_idx.push_back(i); found = true; break; }
            }
            if (!found) return ExecResult{false, "Column '" + name + "' not found"};
        }
    }

    ExecResult result;
    result.ok = true;
    for (int i : col_idx) result.columns.push_back(schema->columns[i].name);

    BPlusTree tree = openTree(*schema);
    tree.scanAll([&](int64_t, const uint8_t* data) {
        Row row = schema->deserialize(data);
        if (s.where && !evalCondition(*s.where, row, *schema)) return;
        std::vector<std::string> out_row;
        for (int i : col_idx) out_row.push_back(fmtValue(row.values[i]));
        result.rows.push_back(std::move(out_row));
    });
    result.message = std::to_string(result.rows.size()) + " row(s)";
    return result;
}

ExecResult Executor::execUpdate(const UpdateStmt& s) {
    Schema* schema = catalog_.getTable(s.table);
    if (!schema) return ExecResult{false, "Table '" + s.table + "' not found"};

    int col_idx = -1;
    for (int i = 0; i < (int)schema->columns.size(); ++i) {
        if (schema->columns[i].name == s.col) { col_idx = i; break; }
    }
    if (col_idx < 0) return ExecResult{false, "Column '" + s.col + "' not found"};

    BPlusTree tree = openTree(*schema);
    int pk = schema->pkColumn();

    std::vector<std::pair<int64_t, std::vector<uint8_t>>> to_update;
    tree.scanAll([&](int64_t key, const uint8_t* data) {
        Row row = schema->deserialize(data);
        if (s.where && !evalCondition(*s.where, row, *schema)) return;
        to_update.push_back({key, {data, data + schema->rowSize()}});
    });

    for (auto& [key, old_buf] : to_update) {
        Row row = schema->deserialize(old_buf.data());
        row.values[col_idx] = parseValue(s.val, schema->columns[col_idx]);

        std::vector<uint8_t> new_buf(schema->rowSize());
        schema->serialize(row, new_buf.data());
        int64_t new_key = (pk >= 0) ? std::get<int64_t>(row.values[pk]) : key;

        tree.remove(key);
        tree.insert(new_key, new_buf.data());

        if (active_txn_ != INVALID_TXN) {
            LogRecord rec;
            rec.txn_id = active_txn_; rec.type = LogType::UPDATE;
            rec.table_name = s.table; rec.key = key;
            rec.before = old_buf; rec.after = new_buf;
            wal_.append(rec);
        }
    }
    catalog_.flush();
    return ExecResult{true, std::to_string(to_update.size()) + " row(s) updated"};
}

ExecResult Executor::execDelete(const DeleteStmt& s) {
    Schema* schema = catalog_.getTable(s.table);
    if (!schema) return ExecResult{false, "Table '" + s.table + "' not found"};

    BPlusTree tree = openTree(*schema);
    std::vector<std::pair<int64_t, std::vector<uint8_t>>> to_delete;

    tree.scanAll([&](int64_t key, const uint8_t* data) {
        Row row = schema->deserialize(data);
        if (s.where && !evalCondition(*s.where, row, *schema)) return;
        to_delete.push_back({key, {data, data + schema->rowSize()}});
    });

    for (auto& [key, buf] : to_delete) {
        tree.remove(key);
        if (active_txn_ != INVALID_TXN) {
            LogRecord rec;
            rec.txn_id = active_txn_; rec.type = LogType::DELETE;
            rec.table_name = s.table; rec.key = key; rec.before = buf;
            wal_.append(rec);
            txnmgr_.get(active_txn_)->undo_log.push_back({LogType::INSERT, s.table, key, buf});
        }
    }
    catalog_.flush();
    return ExecResult{true, std::to_string(to_delete.size()) + " row(s) deleted"};
}

ExecResult Executor::execBegin() {
    if (active_txn_ != INVALID_TXN) return ExecResult{false, "Transaction already active"};
    active_txn_ = txnmgr_.begin()->id;
    return ExecResult{true, "Transaction started"};
}

ExecResult Executor::execCommit() {
    if (active_txn_ == INVALID_TXN) return ExecResult{false, "No active transaction"};
    txnmgr_.commit(active_txn_);
    active_txn_ = INVALID_TXN;
    pool_.flushAll();
    return ExecResult{true, "Committed"};
}

ExecResult Executor::execRollback() {
    if (active_txn_ == INVALID_TXN) return ExecResult{false, "No active transaction"};
    txnmgr_.abort(active_txn_, [this](const UndoEntry& u) {
        Schema* schema = catalog_.getTable(u.table_name);
        if (!schema) return;
        BPlusTree tree = openTree(*schema);
        if (u.op == LogType::DELETE)      tree.remove(u.key);
        else if (u.op == LogType::INSERT) tree.insert(u.key, u.data.data());
        catalog_.flush();
    });
    active_txn_ = INVALID_TXN;
    pool_.flushAll();
    return ExecResult{true, "Rolled back"};
}
