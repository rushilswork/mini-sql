#include "catalog/Catalog.h"
#include <fstream>
#include <stdexcept>
#include <cstring>

Catalog::Catalog(const std::string& dir) : path_(dir + "/catalog.dat") {
    load();
}
Catalog::~Catalog() { flush(); }

bool Catalog::createTable(const Schema& schema) {
    std::string n(schema.name);
    if (tables_.count(n)) return false;
    tables_[n] = schema;
    flush();
    return true;
}

bool Catalog::dropTable(const std::string& name) {
    if (!tables_.count(name)) return false;
    tables_.erase(name);
    flush();
    return true;
}

Schema* Catalog::getTable(const std::string& name) {
    auto it = tables_.find(name);
    return it == tables_.end() ? nullptr : &it->second;
}

std::vector<std::string> Catalog::tableNames() const {
    std::vector<std::string> v;
    for (const auto& [k, _] : tables_) v.push_back(k);
    return v;
}

void Catalog::load() {
    std::ifstream f(path_, std::ios::binary);
    if (!f) return;

    uint32_t num = 0;
    f.read(reinterpret_cast<char*>(&num), 4);

    for (uint32_t t = 0; t < num; ++t) {
        Schema s;
        f.read(s.name, MAX_TABLE_NAME);

        uint32_t ncols = 0;
        f.read(reinterpret_cast<char*>(&ncols), 4);
        s.columns.resize(ncols);
        for (uint32_t i = 0; i < ncols; ++i) {
            f.read(reinterpret_cast<char*>(&s.columns[i]), sizeof(Column));
        }

        uint32_t rp = 0;
        f.read(reinterpret_cast<char*>(&rp), 4);
        s.root_page = rp;
        f.read(reinterpret_cast<char*>(&s.next_rowid), 8);

        tables_[std::string(s.name)] = s;
    }
}

void Catalog::flush() {
    std::ofstream f(path_, std::ios::binary | std::ios::trunc);
    if (!f) throw std::runtime_error("Catalog: cannot write " + path_);

    uint32_t num = static_cast<uint32_t>(tables_.size());
    f.write(reinterpret_cast<const char*>(&num), 4);

    for (const auto& [name, s] : tables_) {
        f.write(s.name, MAX_TABLE_NAME);
        uint32_t ncols = static_cast<uint32_t>(s.columns.size());
        f.write(reinterpret_cast<const char*>(&ncols), 4);
        for (const auto& col : s.columns)
            f.write(reinterpret_cast<const char*>(&col), sizeof(Column));
        uint32_t rp = s.root_page;
        f.write(reinterpret_cast<const char*>(&rp), 4);
        f.write(reinterpret_cast<const char*>(&s.next_rowid), 8);
    }
}
