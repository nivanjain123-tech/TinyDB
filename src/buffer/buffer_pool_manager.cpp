#include "tinydb/buffer/buffer_pool_manager.h"
#include "tinydb/utils/error.h"
#include "tinydb/utils/logger.h"

#include <cstring>

namespace tinydb {

// ============================================================================
// Constructor / Destructor
// ============================================================================

BufferPoolManager::BufferPoolManager(size_t pool_size, DiskManager* disk_manager)
    : pool_size_(pool_size),
      pages_(pool_size),
      pin_count_(pool_size, 0),
      dirty_flags_(pool_size, false),
      replacer_(pool_size),
      disk_manager_(disk_manager) {

    if (disk_manager_ == nullptr) {
        throw BufferException("DiskManager cannot be null");
    }

    // Initially, all frames are free
    for (size_t i = 0; i < pool_size_; ++i) {
        free_list_.push_back(static_cast<frame_id_t>(i));
    }

    LOG_INFO("Buffer pool initialized with " + std::to_string(pool_size) +
             " frames (" + std::to_string(pool_size * PAGE_SIZE / 1024) + " KB)");
}

BufferPoolManager::~BufferPoolManager() {
    FlushAllPages();
}

// ============================================================================
// FetchPage — The Core Buffer Pool Operation
// ============================================================================
// This is the most important method. It implements the standard buffer pool
// fetch algorithm:
//   1. Check if page is already in pool (cache hit)
//   2. If not, find a frame (free list or LRU eviction)
//   3. If evicting a dirty frame, flush it first
//   4. Read the requested page from disk into the frame
//   5. Pin the page and return

Page* BufferPoolManager::FetchPage(page_id_t page_id) {
    std::lock_guard<std::mutex> lock(latch_);

    // Step 1: Check page table for cache hit
    auto it = page_table_.find(page_id);
    if (it != page_table_.end()) {
        frame_id_t frame_id = it->second;
        pin_count_[frame_id]++;
        replacer_.Pin(frame_id);  // Remove from LRU (not evictable while pinned)
        hits_++;
        return &pages_[frame_id];
    }

    // Cache miss
    misses_++;

    // Step 2: Find a frame to use
    frame_id_t frame_id = FindVictimFrame();
    if (frame_id == INVALID_FRAME_ID) {
        LOG_WARNING("Buffer pool full: all frames are pinned");
        return nullptr;  // All pages are pinned, can't evict anything
    }

    // Step 3: If the victim frame holds a dirty page, flush it
    if (dirty_flags_[frame_id]) {
        page_id_t old_page_id = pages_[frame_id].GetPageId();
        disk_manager_->WritePage(old_page_id, pages_[frame_id].GetData());
        dirty_flags_[frame_id] = false;
        LOG_DEBUG("Flushed dirty page " + std::to_string(old_page_id) +
                  " before eviction");
    }

    // Remove old page from page table if this frame was in use
    page_id_t old_page_id = pages_[frame_id].GetPageId();
    if (old_page_id != INVALID_PAGE_ID) {
        page_table_.erase(old_page_id);
    }

    // Step 4: Read the new page from disk
    disk_manager_->ReadPage(page_id, pages_[frame_id].GetData());

    // Step 5: Update metadata
    pages_[frame_id].SetPageId(page_id);
    page_table_[page_id] = frame_id;
    pin_count_[frame_id] = 1;
    dirty_flags_[frame_id] = false;
    replacer_.Pin(frame_id);

    return &pages_[frame_id];
}

// ============================================================================
// NewPage — Allocate and Load a Fresh Page
// ============================================================================

Page* BufferPoolManager::NewPage(page_id_t* page_id) {
    std::lock_guard<std::mutex> lock(latch_);

    // Find a frame
    frame_id_t frame_id = FindVictimFrame();
    if (frame_id == INVALID_FRAME_ID) {
        return nullptr;
    }

    // Flush dirty victim if necessary
    if (dirty_flags_[frame_id]) {
        page_id_t old_page_id = pages_[frame_id].GetPageId();
        disk_manager_->WritePage(old_page_id, pages_[frame_id].GetData());
        dirty_flags_[frame_id] = false;
    }

    // Remove old mapping
    page_id_t old_page_id = pages_[frame_id].GetPageId();
    if (old_page_id != INVALID_PAGE_ID) {
        page_table_.erase(old_page_id);
    }

    // Allocate a new page on disk
    *page_id = disk_manager_->AllocatePage();

    // Initialize the page in the frame
    pages_[frame_id].Init(*page_id);

    // Update metadata
    page_table_[*page_id] = frame_id;
    pin_count_[frame_id] = 1;
    dirty_flags_[frame_id] = true;  // New page is considered dirty
    replacer_.Pin(frame_id);

    LOG_DEBUG("Created new page " + std::to_string(*page_id) +
              " in frame " + std::to_string(frame_id));

    return &pages_[frame_id];
}

// ============================================================================
// UnpinPage — Release a Page After Use
// ============================================================================

bool BufferPoolManager::UnpinPage(page_id_t page_id, bool is_dirty) {
    std::lock_guard<std::mutex> lock(latch_);

    auto it = page_table_.find(page_id);
    if (it == page_table_.end()) {
        return false;  // Page not in pool
    }

    frame_id_t frame_id = it->second;

    // Track dirty status — once dirty, stays dirty until flushed
    if (is_dirty) {
        dirty_flags_[frame_id] = true;
    }

    if (pin_count_[frame_id] <= 0) {
        return false;  // Already fully unpinned
    }

    pin_count_[frame_id]--;

    // When pin count reaches 0, the page becomes an eviction candidate
    if (pin_count_[frame_id] == 0) {
        replacer_.Unpin(frame_id);
    }

    return true;
}

// ============================================================================
// FlushPage — Write a Dirty Page to Disk
// ============================================================================

bool BufferPoolManager::FlushPage(page_id_t page_id) {
    std::lock_guard<std::mutex> lock(latch_);

    auto it = page_table_.find(page_id);
    if (it == page_table_.end()) {
        return false;
    }

    frame_id_t frame_id = it->second;
    disk_manager_->WritePage(page_id, pages_[frame_id].GetData());
    dirty_flags_[frame_id] = false;

    return true;
}

// ============================================================================
// DeletePage — Remove from Pool and Deallocate on Disk
// ============================================================================

bool BufferPoolManager::DeletePage(page_id_t page_id) {
    std::lock_guard<std::mutex> lock(latch_);

    auto it = page_table_.find(page_id);
    if (it == page_table_.end()) {
        // Page not in pool — just deallocate on disk
        disk_manager_->DeallocatePage(page_id);
        return true;
    }

    frame_id_t frame_id = it->second;

    // Can't delete a pinned page
    if (pin_count_[frame_id] > 0) {
        return false;
    }

    // Remove from data structures
    page_table_.erase(it);
    replacer_.Pin(frame_id);  // Remove from LRU
    pin_count_[frame_id] = 0;
    dirty_flags_[frame_id] = false;
    pages_[frame_id].ResetMemory();

    // Return frame to free list
    free_list_.push_back(frame_id);

    // Deallocate on disk
    disk_manager_->DeallocatePage(page_id);

    return true;
}

// ============================================================================
// FlushAllPages — Persist All Dirty Pages
// ============================================================================

void BufferPoolManager::FlushAllPages() {
    std::lock_guard<std::mutex> lock(latch_);

    for (auto& [page_id, frame_id] : page_table_) {
        if (dirty_flags_[frame_id]) {
            disk_manager_->WritePage(page_id, pages_[frame_id].GetData());
            dirty_flags_[frame_id] = false;
        }
    }

    LOG_INFO("Flushed all dirty pages to disk");
}

// ============================================================================
// Internal: Find a Victim Frame
// ============================================================================
// Priority: free list first, then LRU eviction.
// Returns INVALID_FRAME_ID if no frame is available.

frame_id_t BufferPoolManager::FindVictimFrame() {
    if (!free_list_.empty()) {
        frame_id_t frame_id = free_list_.front();
        free_list_.pop_front();
        return frame_id;
    }

    frame_id_t frame_id = INVALID_FRAME_ID;
    if (replacer_.Victim(&frame_id)) {
        return frame_id;
    }

    return INVALID_FRAME_ID;
}

// ============================================================================
// Statistics
// ============================================================================

size_t BufferPoolManager::GetPoolSize() const { return pool_size_; }
uint64_t BufferPoolManager::GetHitCount() const { return hits_; }
uint64_t BufferPoolManager::GetMissCount() const { return misses_; }

double BufferPoolManager::GetHitRatio() const {
    uint64_t total = hits_ + misses_;
    if (total == 0) return 0.0;
    return static_cast<double>(hits_) / static_cast<double>(total);
}

}  // namespace tinydb
