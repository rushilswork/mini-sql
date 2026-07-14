#pragma once
#include "Schema.h"
#include <string>
#include <unordered_map>
#include <optional>

// Persists table schemas to catalog.dat in the database directory.
// Format: [uint32_t num_tables] [TableEntry...] repeated
// TableEntry: [char name[64]] [uint32_t num_cols] [Column * num_cols]
//             [uint32_t root_page] [int64_t next_rowid]
class Catalog {
public:
    explicit Catalog(const std::string& dir);
    ~Catalog();

    bool createTable(const Schema& schema);
    bool dropTable(const std::string& name);
    Schema* getTable(const std::string& name);
    std::vector<std::string> tableNames() const;

    // Call after modifying a schema (e.g. root_page or next_rowid changed).
    void flush();

private:
    std::string path_;
    std::unordered_map<std::string, Schema> tables_;

    void load();
};
