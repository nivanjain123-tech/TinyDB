#pragma once

#include "tinydb/utils/types.h"

#include <fstream>
#include <mutex>
#include <set>
#include <string>

namespace tinydb {

// ============================================================================
// DiskManager — Manages Page-Level I/O to the Database File
// ============================================================================
// The DiskManager is the lowest layer of the storage stack. It provides
// a simple interface for reading and writing fixed-size (4 KB) pages
// to a single database file.
//
// File layout:
//   [Page 0][Page 1][Page 2]...[Page N]
//   Each page occupies exactly PAGE_SIZE bytes at offset page_id * PAGE_SIZE.
//
// Design decisions:
//   - Single file per database (like SQLite) for simplicity
//   - std::fstream for cross-platform binary I/O
//   - Page allocation is append-only; deallocation adds to a free set
//     that is checked before allocating new pages
//   - No file header/meta page in this version (the catalog manages metadata)

class DiskManager {
public:
    /// Opens or creates the database file at the given path.
    /// If the file exists, calculates next_page_id_ from the file size.
    explicit DiskManager(const std::string& db_file_path);

    /// Flushes and closes the database file.
    ~DiskManager();

    // Disable copy (the file handle is not copyable)
    DiskManager(const DiskManager&) = delete;
    DiskManager& operator=(const DiskManager&) = delete;

    /// Reads a full page from disk into the provided buffer.
    /// @param page_id The page to read
    /// @param data Buffer of at least PAGE_SIZE bytes
    void ReadPage(page_id_t page_id, char* data);

    /// Writes a full page from the provided buffer to disk.
    /// @param page_id The page to write
    /// @param data Buffer of exactly PAGE_SIZE bytes
    void WritePage(page_id_t page_id, const char* data);

    /// Allocates a new page on disk. If freed pages exist, reuses one;
    /// otherwise extends the file.
    /// @return The page_id of the newly allocated page
    page_id_t AllocatePage();

    /// Marks a page as free for future reuse.
    void DeallocatePage(page_id_t page_id);

    /// Returns the total number of allocated pages (including freed ones).
    page_id_t GetNumPages() const;

    /// Returns the database file path.
    const std::string& GetFilePath() const;

private:
    std::string file_path_;
    std::fstream db_file_;
    page_id_t next_page_id_;       // Next page_id to allocate if free set is empty
    std::set<page_id_t> free_pages_;  // Pages that have been deallocated
    mutable std::mutex latch_;     // Protects file operations and state
};

}  // namespace tinydb
