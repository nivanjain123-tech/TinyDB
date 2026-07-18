#pragma once

#include "tinydb/buffer/lru_replacer.h"
#include "tinydb/page/page.h"
#include "tinydb/storage/disk_manager.h"
#include "tinydb/utils/types.h"

#include <list>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace tinydb {

// ============================================================================
// BufferPoolManager — In-Memory Page Cache
// ============================================================================
// The buffer pool is the critical performance layer between the execution
// engine and disk. It maintains a fixed-size array of page frames in memory,
// using LRU replacement to decide which pages to evict when the pool is full.
//
// Key concepts:
//   - Frame: a slot in memory that can hold one page
//   - Pin count: number of active users of a page. A page with pin_count > 0
//     cannot be evicted (it's being read or written by someone)
//   - Dirty flag: set when a page is modified. Dirty pages must be flushed
//     to disk before eviction
//
// Thread safety: All public methods acquire latch_ (a std::mutex).
// This is coarse-grained but correct. Fine-grained locking (per-page latches)
// would be a future optimization.
//
// Design decision: We use a single mutex rather than per-page latches because:
//   1. The buffer pool operations are short (microseconds)
//   2. Contention is low for single-threaded CLI use
//   3. Correctness is easier to verify
// A real production system would use per-page latches + latch-free page table.

class BufferPoolManager {
public:
    /// Creates a buffer pool with the given number of frames.
    /// @param pool_size Number of page frames
    /// @param disk_manager Non-owning pointer to the disk manager
    BufferPoolManager(size_t pool_size, DiskManager* disk_manager);

    /// Destructor: flushes all dirty pages before releasing resources.
    ~BufferPoolManager();

    // Disable copy
    BufferPoolManager(const BufferPoolManager&) = delete;
    BufferPoolManager& operator=(const BufferPoolManager&) = delete;

    /// Fetches a page from the buffer pool. If the page is not in memory,
    /// it is read from disk (evicting an LRU page if necessary).
    /// The page's pin count is incremented.
    /// @return Pointer to the page, or nullptr if all pages are pinned
    Page* FetchPage(page_id_t page_id);

    /// Allocates a new page on disk and loads it into the buffer pool.
    /// @param[out] page_id Set to the new page's ID
    /// @return Pointer to the new page, or nullptr if pool is full
    Page* NewPage(page_id_t* page_id);

    /// Decrements the pin count for a page. When pin_count reaches 0,
    /// the page becomes eligible for eviction.
    /// @param is_dirty Set to true if the page was modified
    /// @return false if the page is not in the pool
    bool UnpinPage(page_id_t page_id, bool is_dirty);

    /// Writes a dirty page to disk immediately.
    /// @return false if the page is not in the pool
    bool FlushPage(page_id_t page_id);

    /// Removes a page from the buffer pool and deallocates it on disk.
    /// The page must have pin_count == 0.
    /// @return false if page is pinned or not in pool
    bool DeletePage(page_id_t page_id);

    /// Flushes all dirty pages to disk. Called during shutdown.
    void FlushAllPages();

    /// Returns the number of frames in the pool.
    size_t GetPoolSize() const;

    /// Returns the underlying disk manager
    DiskManager* GetDiskManager() const { return disk_manager_; }

    // ── Cache Statistics ─────────────────────────────────────────────────
    uint64_t GetHitCount() const;
    uint64_t GetMissCount() const;
    double GetHitRatio() const;

private:
    /// Finds a free frame or evicts one via LRU. Returns INVALID_FRAME_ID if
    /// all frames are pinned and none are evictable.
    frame_id_t FindVictimFrame();

    size_t pool_size_;
    std::vector<Page> pages_;                     // The frame array
    std::vector<int> pin_count_;                  // Pin count per frame
    std::vector<bool> dirty_flags_;               // Dirty flag per frame
    std::unordered_map<page_id_t, frame_id_t> page_table_;  // page→frame mapping
    std::list<frame_id_t> free_list_;             // Available frames
    LRUReplacer replacer_;                        // LRU eviction policy
    DiskManager* disk_manager_;                   // Non-owning

    mutable std::mutex latch_;                    // Protects all state

    // Cache performance counters
    uint64_t hits_{0};
    uint64_t misses_{0};
};

}  // namespace tinydb
