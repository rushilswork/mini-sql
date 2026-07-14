#pragma once
#include <string>
#include <vector>
#include <memory>
#include <optional>
#include <variant>

// ── Value literals ────────────────────────────────────────────────────────────

struct ColDef {
    std::string name;
    std::string type;   // "INT", "FLOAT", "TEXT"
    bool        primary_key = false;
};

// ── Expressions (for WHERE) ───────────────────────────────────────────────────

enum class OpType { EQ, NEQ, LT, GT, LEQ, GEQ };

struct Condition {
    std::string col;
    OpType      op;
    std::string val;  // always stored as string; executor converts
};

// ── Statement nodes ───────────────────────────────────────────────────────────

struct CreateTableStmt {
    std::string          table;
    std::vector<ColDef>  columns;
};

struct DropTableStmt {
    std::string table;
};

struct InsertStmt {
    std::string                       table;
    std::vector<std::string>          values;  // raw string literals
};

struct SelectStmt {
    std::vector<std::string>          cols;    // empty = SELECT *
    std::string                       table;
    std::optional<Condition>          where;
};

struct UpdateStmt {
    std::string                       table;
    std::string                       col;
    std::string                       val;
    std::optional<Condition>          where;
};

struct DeleteStmt {
    std::string                       table;
    std::optional<Condition>          where;
};

struct BeginStmt   {};
struct CommitStmt  {};
struct RollbackStmt{};

using Stmt = std::variant<
    CreateTableStmt, DropTableStmt,
    InsertStmt, SelectStmt, UpdateStmt, DeleteStmt,
    BeginStmt, CommitStmt, RollbackStmt
>;
