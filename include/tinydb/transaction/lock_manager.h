#pragma once

#include "tinydb/utils/types.h"

#include <mutex>
#include <shared_mutex>
#include <unordered_map>

namespace tinydb {

// ============================================================================
// LockManager — Page-Level Locking for Concurrency Control
// ============================================================================
// Provides shared (read) and exclusive (write) locks at page granularity.
// Uses std::shared_mutex for reader-writer semantics:
//   - Multiple readers can hold shared locks simultaneously
//   - An exclusive lock blocks all other readers and writers
//
// Design decision: Page-level (not row-level) locking. Row-level locking
// reduces contention but requires more complex deadlock detection. Page-level
// is simpler and appropriate for TinyDB's educational scope.

class LockManager {
public:
    /// Acquires a shared (read) lock on the given page.
    void LockShared(page_id_t page_id) {
        GetLock(page_id).lock_shared();
    }

    /// Acquires an exclusive (write) lock on the given page.
    void LockExclusive(page_id_t page_id) {
        GetLock(page_id).lock();
    }

    /// Releases a shared lock on the given page.
    void UnlockShared(page_id_t page_id) {
        GetLock(page_id).unlock_shared();
    }

    /// Releases an exclusive lock on the given page.
    void UnlockExclusive(page_id_t page_id) {
        GetLock(page_id).unlock();
    }

private:
    /// Lazily creates a shared_mutex for each page_id on first access.
    std::shared_mutex& GetLock(page_id_t page_id) {
        std::lock_guard<std::mutex> guard(map_latch_);
        return lock_table_[page_id];
    }

    std::mutex map_latch_;
    std::unordered_map<page_id_t, std::shared_mutex> lock_table_;
};

}  // namespace tinydb
