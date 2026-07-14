#pragma once
#include "Page.h"
#include <string>
#include <fstream>

// Reads and writes fixed-size pages to a single database file.
// Page 0 is the meta/header page; user pages start from 1.
class DiskManager {
public:
    explicit DiskManager(const std::string& path);
    ~DiskManager();

    void readPage(PageId id, Page& page);
    void writePage(const Page& page);

    // Allocates a new page at the end of the file and returns its id.
    PageId allocatePage();

    PageId totalPages() const { return total_pages_; }

private:
    std::fstream file_;
    std::string  path_;
    PageId       total_pages_ = 0;
};
