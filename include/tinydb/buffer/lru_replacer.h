#pragma once

#include "tinydb/utils/types.h"

#include <list>
#include <unordered_map>
#include <cstddef>

namespace tinydb {

// ============================================================================
// LRUReplacer — Least Recently Used Page Replacement Policy
// ============================================================================
// Tracks which buffer pool frames are eligible for eviction and selects
// the least recently used frame when eviction is needed.
//
// Implementation: Doubly-linked list + hash map.
//   - List: ordered from most recently used (back) to least recently used (front)
//   - HashMap: maps frame_id → list iterator for O(1) lookup
//
// All operations are O(1):
//   - Pin(frame_id):   remove from list (frame in use, not evictable)
//   - Unpin(frame_id): add to back of list (frame available for eviction)
//   - Victim():        remove from front (least recently used)
//
// This is the same approach used in Linux's page cache and most RDBMS
// buffer pool implementations.
//
// Alternative considered: LRU-K (tracks K most recent accesses per page).
// LRU-K is better at handling sequential scan pollution but adds
// significant complexity. Plain LRU is appropriate for this project's
// scope and still demonstrates the core concept.

class LRUReplacer {
public:
    /// Creates a replacer that can track up to `capacity` frames.
    explicit LRUReplacer(size_t capacity);

    /// Evicts the least recently used frame.
    /// @param[out] frame_id Set to the evicted frame's ID
    /// @return true if a frame was evicted, false if no frames are evictable
    bool Victim(frame_id_t* frame_id);

    /// Marks a frame as in-use (pinned). Removes it from eviction candidates.
    /// Called when a page in this frame is actively being used.
    void Pin(frame_id_t frame_id);

    /// Marks a frame as available for eviction. Adds it to the back of
    /// the LRU list (most recently used position).
    /// Called when a page's pin count drops to 0.
    void Unpin(frame_id_t frame_id);

    /// Returns the number of frames currently eligible for eviction.
    size_t Size() const;

private:
    size_t capacity_;

    // LRU list: front = least recently used, back = most recently used
    std::list<frame_id_t> lru_list_;

    // Maps frame_id → iterator into lru_list_ for O(1) removal
    std::unordered_map<frame_id_t, std::list<frame_id_t>::iterator> lru_map_;
};

}  // namespace tinydb
