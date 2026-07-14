#include "storage/DiskManager.h"
#include <stdexcept>
#include <cstring>

DiskManager::DiskManager(const std::string& path) : path_(path) {
    // Open existing or create new.
    file_.open(path, std::ios::in | std::ios::out | std::ios::binary);
    if (!file_.is_open()) {
        file_.open(path, std::ios::in | std::ios::out | std::ios::binary | std::ios::trunc);
    }
    if (!file_.is_open())
        throw std::runtime_error("DiskManager: cannot open " + path);

    file_.seekg(0, std::ios::end);
    std::streamsize size = file_.tellg();
    total_pages_ = static_cast<PageId>(size / PAGE_SIZE);
}

DiskManager::~DiskManager() {
    file_.flush();
    file_.close();
}

void DiskManager::readPage(PageId id, Page& page) {
    if (id >= total_pages_)
        throw std::runtime_error("DiskManager: readPage out of range");
    file_.seekg(static_cast<std::streamoff>(id) * PAGE_SIZE);
    file_.read(reinterpret_cast<char*>(page.data.data()), PAGE_SIZE);
    if (!file_)
        throw std::runtime_error("DiskManager: read failed for page " + std::to_string(id));
    page.page_id   = id;
    page.is_dirty  = false;
    page.pin_count = 0;
}

void DiskManager::writePage(const Page& page) {
    file_.seekp(static_cast<std::streamoff>(page.page_id) * PAGE_SIZE);
    file_.write(reinterpret_cast<const char*>(page.data.data()), PAGE_SIZE);
    file_.flush();
    if (!file_)
        throw std::runtime_error("DiskManager: write failed for page " + std::to_string(page.page_id));
}

PageId DiskManager::allocatePage() {
    PageId id = total_pages_++;
    // Extend the file by one blank page.
    file_.seekp(static_cast<std::streamoff>(id) * PAGE_SIZE);
    std::array<char, PAGE_SIZE> blank{};
    file_.write(blank.data(), PAGE_SIZE);
    file_.flush();
    return id;
}
