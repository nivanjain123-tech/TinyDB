#pragma once

#include "tinydb/buffer/buffer_pool_manager.h"
#include "tinydb/storage/record.h"
#include "tinydb/utils/types.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace tinydb {

// ============================================================================
// Table and Index metadata structures
// ============================================================================

struct TableInfo {
    std::string name;
    Schema schema;
    page_id_t first_page_id;  // Head of the table's linked page chain
};

struct IndexInfo {
    std::string name;
    std::string table_name;
    std::string column_name;
    page_id_t root_page_id;
};

// ============================================================================
// Catalog — Metadata Manager
// ============================================================================
// The Catalog is TinyDB's system catalog. It stores metadata about all
// tables and indexes in memory, backed by the buffer pool for persistence.
//
// Design decision: In-memory maps provide O(1) lookup by name. A production
// system would persist the catalog to dedicated system pages; for TinyDB,
// we persist implicitly by keeping table data pages on disk while storing
// metadata in memory (reconstructed from schema if needed).

class Catalog {
public:
    explicit Catalog(BufferPoolManager* bpm);

    // ── Table Operations ─────────────────────────────────────────────────

    /// Creates a new table with the given schema. Allocates the first
    /// data page for the table. Throws CatalogException if table exists.
    void CreateTable(const std::string& name, const Schema& schema);

    /// Drops a table and all its associated indexes.
    /// Throws CatalogException if table doesn't exist.
    void DropTable(const std::string& name);

    /// Returns a pointer to the TableInfo, or nullptr if not found.
    TableInfo* GetTable(const std::string& name);

    /// Returns a list of all table names.
    std::vector<std::string> GetTableNames() const;

    /// Returns true if the table exists.
    bool TableExists(const std::string& name) const;

    // ── Index Operations ─────────────────────────────────────────────────

    /// Registers a new index in the catalog.
    void CreateIndex(const std::string& idx_name, const std::string& table_name,
                     const std::string& column_name);

    /// Returns the IndexInfo for the given index name, or nullptr.
    IndexInfo* GetIndex(const std::string& idx_name);

    /// Returns the IndexInfo for an index on the given table+column, or nullptr.
    IndexInfo* GetIndexForColumn(const std::string& table_name,
                                  const std::string& col_name);

    /// Returns true if an index with this name exists.
    bool IndexExists(const std::string& idx_name) const;

    // ── Persistence ──────────────────────────────────────────────────────

    /// Serializes the catalog to a specific page (default: 0)
    void SaveToDisk(page_id_t meta_page_id = 0);

    /// Deserializes the catalog from a specific page (default: 0)
    void LoadFromDisk(page_id_t meta_page_id = 0);

private:
    BufferPoolManager* bpm_;
    std::unordered_map<std::string, TableInfo> tables_;
    std::unordered_map<std::string, IndexInfo> indexes_;
};

}  // namespace tinydb
