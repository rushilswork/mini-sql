#pragma once
#include "common/Config.h"
#include "common/Types.h"
#include <string>
#include <vector>
#include <variant>
#include <stdexcept>
#include <cstring>

enum class ColType { INT, FLOAT, TEXT };

struct Column {
    char    name[MAX_COL_NAME];
    ColType type;
    size_t  size;       // storage bytes: 8 for INT/FLOAT, MAX_TEXT_LEN for TEXT
    bool    primary_key = false;

    static Column makeInt(const std::string& n, bool pk = false) {
        Column c{}; c.type = ColType::INT; c.size = 8; c.primary_key = pk;
        std::strncpy(c.name, n.c_str(), MAX_COL_NAME - 1);
        return c;
    }
    static Column makeFloat(const std::string& n) {
        Column c{}; c.type = ColType::FLOAT; c.size = 8;
        std::strncpy(c.name, n.c_str(), MAX_COL_NAME - 1);
        return c;
    }
    static Column makeText(const std::string& n) {
        Column c{}; c.type = ColType::TEXT; c.size = MAX_TEXT_LEN;
        std::strncpy(c.name, n.c_str(), MAX_COL_NAME - 1);
        return c;
    }
};

// A Row is a vector of typed values mirroring a table's schema.
using Value = std::variant<int64_t, double, std::string>;

struct Row {
    std::vector<Value> values;
};

struct Schema {
    char                name[MAX_TABLE_NAME]{};
    std::vector<Column> columns;
    PageId              root_page = INVALID_PAGE;
    RowId               next_rowid = 1;  // auto-increment rowid counter

    size_t rowSize() const {
        size_t sz = 0;
        for (const auto& c : columns) sz += c.size;
        return sz;
    }

    int pkColumn() const {
        for (int i = 0; i < (int)columns.size(); ++i)
            if (columns[i].primary_key) return i;
        return -1;  // -1 = use auto rowid
    }

    // Serialize a Row into a flat byte buffer (must be rowSize() bytes).
    void serialize(const Row& row, uint8_t* buf) const {
        size_t off = 0;
        for (size_t i = 0; i < columns.size(); ++i) {
            const Column& col = columns[i];
            const Value&  val = row.values[i];
            if (col.type == ColType::INT) {
                int64_t v = std::get<int64_t>(val);
                std::memcpy(buf + off, &v, 8);
            } else if (col.type == ColType::FLOAT) {
                double v = std::get<double>(val);
                std::memcpy(buf + off, &v, 8);
            } else {
                const std::string& s = std::get<std::string>(val);
                std::memset(buf + off, 0, MAX_TEXT_LEN);
                std::memcpy(buf + off, s.c_str(), std::min(s.size(), MAX_TEXT_LEN - 1));
            }
            off += col.size;
        }
    }

    // Deserialize a flat byte buffer back into a Row.
    Row deserialize(const uint8_t* buf) const {
        Row row;
        size_t off = 0;
        for (const auto& col : columns) {
            if (col.type == ColType::INT) {
                int64_t v;
                std::memcpy(&v, buf + off, 8);
                row.values.emplace_back(v);
            } else if (col.type == ColType::FLOAT) {
                double v;
                std::memcpy(&v, buf + off, 8);
                row.values.emplace_back(v);
            } else {
                std::string s(reinterpret_cast<const char*>(buf + off),
                              strnlen(reinterpret_cast<const char*>(buf + off), MAX_TEXT_LEN));
                row.values.emplace_back(std::move(s));
            }
            off += col.size;
        }
        return row;
    }
};
