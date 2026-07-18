#include "tinydb/buffer/lru_replacer.h"

namespace tinydb {

// ============================================================================
// Constructor
// ============================================================================

LRUReplacer::LRUReplacer(size_t capacity) : capacity_(capacity) {}

// ============================================================================
// Victim — Evict the Least Recently Used Frame
// ============================================================================
// Removes the frame at the front of the LRU list (the oldest unpinned frame).
// Time complexity: O(1)

bool LRUReplacer::Victim(frame_id_t* frame_id) {
    if (lru_list_.empty()) {
        return false;  // No eviction candidates
    }

    // The front of the list is the least recently used
    *frame_id = lru_list_.front();
    lru_map_.erase(*frame_id);
    lru_list_.pop_front();
    return true;
}

// ============================================================================
// Pin — Remove Frame from Eviction Candidates
// ============================================================================
// When a page is being actively used (pin_count > 0), it must not be
// evicted. We remove it from the LRU list.
// Time complexity: O(1) — hash map gives us the iterator directly

void LRUReplacer::Pin(frame_id_t frame_id) {
    auto it = lru_map_.find(frame_id);
    if (it == lru_map_.end()) {
        return;  // Frame wasn't in the replacer (already pinned or unknown)
    }

    lru_list_.erase(it->second);
    lru_map_.erase(it);
}

// ============================================================================
// Unpin — Add Frame to Eviction Candidates
// ============================================================================
// When a page's pin count drops to 0, it becomes eligible for eviction.
// We add it to the back of the LRU list (most recently used position).
// If the frame is already in the list, we don't add it again.
// Time complexity: O(1)

void LRUReplacer::Unpin(frame_id_t frame_id) {
    // Don't add duplicates
    if (lru_map_.find(frame_id) != lru_map_.end()) {
        return;
    }

    // Don't exceed capacity
    if (lru_list_.size() >= capacity_) {
        return;
    }

    // Add to the back (most recently used)
    lru_list_.push_back(frame_id);
    lru_map_[frame_id] = std::prev(lru_list_.end());
}

// ============================================================================
// Size
// ============================================================================

size_t LRUReplacer::Size() const {
    return lru_list_.size();
}

}  // namespace tinydb
