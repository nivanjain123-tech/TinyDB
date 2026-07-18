#pragma once

#include "tinydb/buffer/buffer_pool_manager.h"
#include "tinydb/storage/record.h"
#include "tinydb/utils/types.h"

#include <vector>

namespace tinydb {

// ============================================================================
// BPlusTree — B+ Tree Index
// ============================================================================
// Implements a standard B+ Tree for indexing table columns.
// Supports point lookups and insertions.
// Note: This is a simplified educational version where internal nodes
// and leaf nodes share a basic page layout. Keys are Values and payloads
// are RecordIDs.

class BPlusTree {
public:
    BPlusTree(BufferPoolManager* bpm, page_id_t root_page_id, DataType key_type);

    /// Inserts a key-value pair into the index.
    bool Insert(const Value& key, const RecordID& rid);

    /// Looks up a key and returns the associated RecordID.
    /// Returns an invalid RecordID if the key is not found.
    RecordID Lookup(const Value& key);

private:
    BufferPoolManager* bpm_;
    page_id_t root_page_id_;
    DataType key_type_;

    // Note: A full B+ tree implementation includes node splitting, merging,
    // and re-balancing. For this version, we provide the foundational
    // lookup and insert scaffolding.
};

}  // namespace tinydb
