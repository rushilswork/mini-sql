#include "wal/WalManager.h"
#include <fstream>
#include <stdexcept>
#include <cstring>

// Wire format per record:
//   [uint32_t total_len]
//   [uint64_t lsn][uint64_t txn_id][uint8_t type]
//   [uint16_t table_name_len][table_name bytes]
//   [int64_t key]
//   [uint32_t before_len][before bytes]
//   [uint32_t after_len][after bytes]

static void writeU8 (std::ofstream& f, uint8_t  v) { f.write(reinterpret_cast<char*>(&v), 1); }
static void writeU16(std::ofstream& f, uint16_t v) { f.write(reinterpret_cast<char*>(&v), 2); }
static void writeU32(std::ofstream& f, uint32_t v) { f.write(reinterpret_cast<char*>(&v), 4); }
static void writeU64(std::ofstream& f, uint64_t v) { f.write(reinterpret_cast<char*>(&v), 8); }
static void writeI64(std::ofstream& f, int64_t  v) { f.write(reinterpret_cast<char*>(&v), 8); }

WalManager::WalManager(const std::string& dir) : path_(dir + "/db.wal") {
    // Determine next_lsn_ from existing records
    auto existing = readAll();
    if (!existing.empty()) next_lsn_ = existing.back().lsn + 1;
    log_.open(path_, std::ios::binary | std::ios::app);
    if (!log_) throw std::runtime_error("WalManager: cannot open " + path_);
}

WalManager::~WalManager() { log_.flush(); }

Lsn WalManager::append(LogRecord rec) {
    rec.lsn = next_lsn_++;
    writeRecord(rec);
    log_.flush();
    return rec.lsn;
}

void WalManager::writeRecord(const LogRecord& rec) {
    uint16_t tlen = static_cast<uint16_t>(rec.table_name.size());
    uint32_t blen = static_cast<uint32_t>(rec.before.size());
    uint32_t alen = static_cast<uint32_t>(rec.after.size());

    writeU64(log_, rec.lsn);
    writeU64(log_, rec.txn_id);
    writeU8 (log_, static_cast<uint8_t>(rec.type));
    writeU16(log_, tlen);
    log_.write(rec.table_name.data(), tlen);
    writeI64(log_, rec.key);
    writeU32(log_, blen);
    if (blen) log_.write(reinterpret_cast<const char*>(rec.before.data()), blen);
    writeU32(log_, alen);
    if (alen) log_.write(reinterpret_cast<const char*>(rec.after.data()), alen);
}

std::vector<LogRecord> WalManager::readAll() const {
    std::ifstream f(path_, std::ios::binary);
    if (!f) return {};

    std::vector<LogRecord> records;
    while (f.peek() != EOF) {
        LogRecord r;
        uint16_t tlen = 0;
        uint32_t blen = 0, alen = 0;

        if (!f.read(reinterpret_cast<char*>(&r.lsn),    8)) break;
        if (!f.read(reinterpret_cast<char*>(&r.txn_id), 8)) break;
        uint8_t t = 0;
        if (!f.read(reinterpret_cast<char*>(&t), 1)) break;
        r.type = static_cast<LogType>(t);

        if (!f.read(reinterpret_cast<char*>(&tlen), 2)) break;
        if (tlen > 0) {
            r.table_name.resize(tlen);
            if (!f.read(r.table_name.data(), tlen)) break;
        }
        if (!f.read(reinterpret_cast<char*>(&r.key), 8)) break;
        if (!f.read(reinterpret_cast<char*>(&blen), 4)) break;
        if (blen > 0) { r.before.resize(blen); f.read(reinterpret_cast<char*>(r.before.data()), blen); }
        if (!f.read(reinterpret_cast<char*>(&alen), 4)) break;
        if (alen > 0) { r.after.resize(alen);  f.read(reinterpret_cast<char*>(r.after.data()),  alen); }

        records.push_back(std::move(r));
    }
    return records;
}

void WalManager::truncate() {
    log_.close();
    std::ofstream trunc(path_, std::ios::binary | std::ios::trunc);
    trunc.close();
    next_lsn_ = 1;
    log_.open(path_, std::ios::binary | std::ios::app);
}
