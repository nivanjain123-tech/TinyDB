#include "tinydb/storage/disk_manager.h"
#include "tinydb/utils/error.h"
#include "tinydb/utils/logger.h"

#include <cstring>

namespace tinydb {

// ============================================================================
// Constructor / Destructor
// ============================================================================

DiskManager::DiskManager(const std::string& db_file_path)
    : file_path_(db_file_path), next_page_id_(0) {

    // Open file for reading and writing in binary mode.
    // std::ios::in | std::ios::out opens for r/w but fails if file doesn't exist.
    // We try that first, then fall back to creating a new file.
    db_file_.open(file_path_,
                  std::ios::in | std::ios::out | std::ios::binary);

    if (!db_file_.is_open()) {
        // File doesn't exist — create it
        db_file_.clear();
        db_file_.open(file_path_,
                      std::ios::in | std::ios::out | std::ios::binary | std::ios::trunc);
        if (!db_file_.is_open()) {
            throw StorageException("Cannot open or create database file: " +
                                   file_path_);
        }
        LOG_INFO("Created new database file: " + file_path_);
    } else {
        db_file_.seekg(0, std::ios::end);
        auto file_size = db_file_.tellg();
        if (file_size > 0) {
            next_page_id_ = static_cast<page_id_t>(file_size) / PAGE_SIZE;
        }
        db_file_.clear(); // Clear any eof/fail bits set by seeking
        db_file_.seekg(0, std::ios::beg);
        LOG_INFO("Opened existing database file: " + file_path_ +
                 " (" + std::to_string(next_page_id_) + " pages)");
    }
}

DiskManager::~DiskManager() {
    if (db_file_.is_open()) {
        db_file_.flush();
        db_file_.close();
    }
}

// ============================================================================
// Page I/O
// ============================================================================

void DiskManager::ReadPage(page_id_t page_id, char* data) {
    std::lock_guard<std::mutex> lock(latch_);

    if (page_id >= next_page_id_) {
        throw StorageException("Cannot read page " + std::to_string(page_id) +
                               ": only " + std::to_string(next_page_id_) +
                               " pages allocated");
    }

    // Seek to the page's position in the file
    auto offset = static_cast<std::streamoff>(page_id) * PAGE_SIZE;
    db_file_.seekg(offset);

    if (!db_file_.good()) {
        throw StorageException("Seek failed for page " +
                               std::to_string(page_id));
    }

    db_file_.read(data, PAGE_SIZE);

    if (!db_file_.good()) {
        throw StorageException("Read failed for page " +
                               std::to_string(page_id));
    }

    LOG_DEBUG("DiskManager::ReadPage " + std::to_string(page_id) +
              " first 4 bytes: " +
              std::to_string((unsigned char)data[0]) + " " +
              std::to_string((unsigned char)data[1]) + " " +
              std::to_string((unsigned char)data[2]) + " " +
              std::to_string((unsigned char)data[3]));
}

void DiskManager::WritePage(page_id_t page_id, const char* data) {
    std::lock_guard<std::mutex> lock(latch_);

    auto offset = static_cast<std::streamoff>(page_id) * PAGE_SIZE;
    db_file_.seekp(offset);

    if (!db_file_.good()) {
        throw StorageException("Seek failed for writing page " +
                               std::to_string(page_id));
    }

    db_file_.write(data, PAGE_SIZE);

    if (!db_file_.good()) {
        throw StorageException("Write failed for page " +
                               std::to_string(page_id));
    }

    // Flush to ensure data reaches stable storage
    db_file_.flush();
}

// ============================================================================
// Page Allocation
// ============================================================================

page_id_t DiskManager::AllocatePage() {
    std::lock_guard<std::mutex> lock(latch_);

    // Prefer reusing a freed page to minimize file growth
    if (!free_pages_.empty()) {
        auto it = free_pages_.begin();
        page_id_t page_id = *it;
        free_pages_.erase(it);
        LOG_DEBUG("Reusing freed page " + std::to_string(page_id));
        return page_id;
    }

    // Allocate a new page at the end of the file
    page_id_t page_id = next_page_id_++;

    // Extend the file by writing a zeroed page
    char zeroed[PAGE_SIZE];
    std::memset(zeroed, 0, PAGE_SIZE);

    auto offset = static_cast<std::streamoff>(page_id) * PAGE_SIZE;
    db_file_.seekp(offset);
    db_file_.write(zeroed, PAGE_SIZE);
    db_file_.flush();

    if (!db_file_.good()) {
        throw StorageException("Failed to allocate page " +
                               std::to_string(page_id));
    }

    LOG_DEBUG("Allocated new page " + std::to_string(page_id));
    return page_id;
}

void DiskManager::DeallocatePage(page_id_t page_id) {
    std::lock_guard<std::mutex> lock(latch_);

    if (page_id >= next_page_id_) {
        throw StorageException("Cannot deallocate page " +
                               std::to_string(page_id) +
                               ": not allocated");
    }

    free_pages_.insert(page_id);
    LOG_DEBUG("Deallocated page " + std::to_string(page_id));
}

// ============================================================================
// Accessors
// ============================================================================

page_id_t DiskManager::GetNumPages() const {
    std::lock_guard<std::mutex> lock(latch_);
    return next_page_id_;
}

const std::string& DiskManager::GetFilePath() const {
    return file_path_;
}

}  // namespace tinydb
