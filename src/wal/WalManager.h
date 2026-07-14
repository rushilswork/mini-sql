#pragma once
#include "LogRecord.h"
#include <fstream>
#include <string>
#include <vector>

// Append-only write-ahead log.
// On recovery, reads all records and replays committed transactions.
class WalManager {
public:
    explicit WalManager(const std::string& dir);
    ~WalManager();

    Lsn append(LogRecord rec);

    // Reads all log records from disk (used during recovery).
    std::vector<LogRecord> readAll() const;

    // Truncates the log file (called after a successful checkpoint).
    void truncate();

private:
    std::string   path_;
    std::ofstream log_;
    Lsn           next_lsn_ = 1;

    void writeRecord(const LogRecord& rec);
};
