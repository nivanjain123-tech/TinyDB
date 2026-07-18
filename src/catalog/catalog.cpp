#include "tinydb/catalog/catalog.h"
#include "tinydb/utils/error.h"
#include "tinydb/utils/logger.h"
#include "tinydb/storage/disk_manager.h"

namespace tinydb {

Catalog::Catalog(BufferPoolManager* bpm) : bpm_(bpm) {
    if (bpm_ == nullptr) {
        throw CatalogException("BufferPoolManager cannot be null");
    }
    // If the database is completely empty, allocate page 0 for the meta page
    if (bpm_->GetDiskManager()->GetNumPages() == 0) {
        page_id_t meta_page_id;
        Page* page = bpm_->NewPage(&meta_page_id);
        if (page) {
            page->Init(meta_page_id);
            // Write 0 tables so it's a valid empty catalog
            int32_t zero = 0;
            std::memcpy(page->GetData(), &zero, sizeof(int32_t));
            bpm_->UnpinPage(meta_page_id, true);
        }
    }
}

// ============================================================================
// Table Operations
// ============================================================================

void Catalog::CreateTable(const std::string& name, const Schema& schema) {
    if (tables_.find(name) != tables_.end()) {
        throw CatalogException("Table '" + name + "' already exists");
    }

    // Allocate the first data page for this table
    page_id_t first_page_id;
    Page* page = bpm_->NewPage(&first_page_id);
    if (page == nullptr) {
        throw CatalogException("Failed to allocate page for table '" + name + "'");
    }
    page->Init(first_page_id);
    bpm_->UnpinPage(first_page_id, true);

    TableInfo info;
    info.name = name;
    info.schema = schema;
    info.first_page_id = first_page_id;
    tables_[name] = std::move(info);

    LOG_INFO("Created table '" + name + "' with " +
             std::to_string(schema.GetColumnCount()) + " columns (first page: " +
             std::to_string(first_page_id) + ")");
    
    SaveToDisk();
}

void Catalog::DropTable(const std::string& name) {
    auto it = tables_.find(name);
    if (it == tables_.end()) {
        throw CatalogException("Table '" + name + "' does not exist");
    }

    // Remove any indexes associated with this table
    for (auto idx_it = indexes_.begin(); idx_it != indexes_.end(); ) {
        if (idx_it->second.table_name == name) {
            LOG_INFO("Dropped index '" + idx_it->first + "' (table dropped)");
            idx_it = indexes_.erase(idx_it);
        } else {
            ++idx_it;
        }
    }

    tables_.erase(it);
    LOG_INFO("Dropped table '" + name + "'");

    SaveToDisk();
}

TableInfo* Catalog::GetTable(const std::string& name) {
    auto it = tables_.find(name);
    if (it == tables_.end()) return nullptr;
    return &it->second;
}

std::vector<std::string> Catalog::GetTableNames() const {
    std::vector<std::string> names;
    names.reserve(tables_.size());
    for (const auto& [name, info] : tables_) {
        names.push_back(name);
    }
    return names;
}

bool Catalog::TableExists(const std::string& name) const {
    return tables_.find(name) != tables_.end();
}

// ============================================================================
// Index Operations
// ============================================================================

void Catalog::CreateIndex(const std::string& idx_name,
                           const std::string& table_name,
                           const std::string& column_name) {
    if (indexes_.find(idx_name) != indexes_.end()) {
        throw CatalogException("Index '" + idx_name + "' already exists");
    }

    if (tables_.find(table_name) == tables_.end()) {
        throw CatalogException("Table '" + table_name + "' does not exist");
    }

    IndexInfo info;
    info.name = idx_name;
    info.table_name = table_name;
    info.column_name = column_name;
    info.root_page_id = INVALID_PAGE_ID;  // Set when index is built
    indexes_[idx_name] = std::move(info);

    LOG_INFO("Created index '" + idx_name + "' on " + table_name +
             "(" + column_name + ")");
}

IndexInfo* Catalog::GetIndex(const std::string& idx_name) {
    auto it = indexes_.find(idx_name);
    if (it == indexes_.end()) return nullptr;
    return &it->second;
}

IndexInfo* Catalog::GetIndexForColumn(const std::string& table_name,
                                        const std::string& col_name) {
    for (auto& [name, info] : indexes_) {
        if (info.table_name == table_name && info.column_name == col_name) {
            return &info;
        }
    }
    return nullptr;
}

bool Catalog::IndexExists(const std::string& idx_name) const {
    return indexes_.find(idx_name) != indexes_.end();
}

// ============================================================================
// Persistence (Serialization / Deserialization)
// ============================================================================
// Simple binary serialization into a single 4KB page.
// Layout:
// [num_tables: int32]
// [table_1: name_len(int32), name, first_page(page_id_t), num_cols(int32)]
//   [col_1: name_len(int32), name, type(DataType), len(uint32)] ...
// [num_indexes: int32] ... (not implemented fully for simplicity)

void Catalog::SaveToDisk(page_id_t meta_page_id) {
    Page* page = bpm_->FetchPage(meta_page_id);
    if (!page) {
        throw CatalogException("Could not fetch meta page to save catalog");
    }

    char* data = page->GetData();
    size_t offset = Page::HEADER_SIZE;

    // Serialize number of tables
    int32_t num_tables = static_cast<int32_t>(tables_.size());
    std::memcpy(data + offset, &num_tables, sizeof(int32_t));
    offset += sizeof(int32_t);

    for (const auto& [name, info] : tables_) {
        int32_t name_len = static_cast<int32_t>(info.name.length());
        std::memcpy(data + offset, &name_len, sizeof(int32_t));
        offset += sizeof(int32_t);

        std::memcpy(data + offset, info.name.data(), static_cast<size_t>(name_len));
        offset += static_cast<size_t>(name_len);

        std::memcpy(data + offset, &info.first_page_id, sizeof(page_id_t));
        offset += sizeof(page_id_t);

        int32_t num_cols = static_cast<int32_t>(info.schema.GetColumns().size());
        std::memcpy(data + offset, &num_cols, sizeof(int32_t));
        offset += sizeof(int32_t);

        for (const auto& col : info.schema.GetColumns()) {
            int32_t col_name_len = static_cast<int32_t>(col.name.length());
            std::memcpy(data + offset, &col_name_len, sizeof(int32_t));
            offset += sizeof(int32_t);

            std::memcpy(data + offset, col.name.data(), static_cast<size_t>(col_name_len));
            offset += static_cast<size_t>(col_name_len);

            std::memcpy(data + offset, &col.type, sizeof(DataType));
            offset += sizeof(DataType);

            std::memcpy(data + offset, &col.max_length, sizeof(uint32_t));
            offset += sizeof(uint32_t);
        }
    }

    bpm_->UnpinPage(meta_page_id, true);
    LOG_INFO("Catalog saved to disk (meta page: " + std::to_string(meta_page_id) + ")");
}

void Catalog::LoadFromDisk(page_id_t meta_page_id) {
    // If the database has fewer pages than the meta page ID, it hasn't been created
    if (static_cast<page_id_t>(bpm_->GetDiskManager()->GetNumPages()) <= meta_page_id) {
        return;
    }

    Page* page = bpm_->FetchPage(meta_page_id);
    if (!page) return; // DB might be completely empty

    char* data = page->GetData();
    size_t offset = Page::HEADER_SIZE;

    int32_t num_tables;
    std::memcpy(&num_tables, data + offset, sizeof(int32_t));
    offset += sizeof(int32_t);

    if (num_tables < 0 || num_tables > 1000) {
        bpm_->UnpinPage(meta_page_id, false);
        return; // Probably an uninitialized page, ignore
    }

    tables_.clear();

    for (int32_t i = 0; i < num_tables; ++i) {
        int32_t name_len;
        std::memcpy(&name_len, data + offset, sizeof(int32_t));
        offset += sizeof(int32_t);

        std::string table_name(data + offset, static_cast<size_t>(name_len));
        offset += static_cast<size_t>(name_len);

        page_id_t first_page_id;
        std::memcpy(&first_page_id, data + offset, sizeof(page_id_t));
        offset += sizeof(page_id_t);

        int32_t num_cols;
        std::memcpy(&num_cols, data + offset, sizeof(int32_t));
        offset += sizeof(int32_t);

        std::vector<Column> columns;
        for (int32_t j = 0; j < num_cols; ++j) {
            int32_t col_name_len;
            std::memcpy(&col_name_len, data + offset, sizeof(int32_t));
            offset += sizeof(int32_t);

            std::string col_name(data + offset, static_cast<size_t>(col_name_len));
            offset += static_cast<size_t>(col_name_len);

            DataType type;
            std::memcpy(&type, data + offset, sizeof(DataType));
            offset += sizeof(DataType);

            uint32_t length;
            std::memcpy(&length, data + offset, sizeof(uint32_t));
            offset += sizeof(uint32_t);

            columns.emplace_back(col_name, type, length);
        }

        TableInfo info;
        info.name = table_name;
        info.schema = Schema(columns);
        info.first_page_id = first_page_id;
        tables_[table_name] = std::move(info);
    }

    bpm_->UnpinPage(meta_page_id, false);
    LOG_INFO("Catalog loaded from disk: " + std::to_string(num_tables) + " tables.");
}

}  // namespace tinydb
