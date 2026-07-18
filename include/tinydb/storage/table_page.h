#pragma once

#include "tinydb/page/page.h"
#include "tinydb/storage/record.h"
#include "tinydb/utils/types.h"

namespace tinydb {

// ============================================================================
// TablePage — Record-Aware Wrapper Around a Raw Page
// ============================================================================
// TablePage adds schema-aware operations on top of the raw Page class.
// It handles Record serialization/deserialization so that upper layers
// (Catalog, Executor) work with Record objects instead of raw bytes.
//
// This separation follows the Single Responsibility Principle:
//   - Page: manages raw bytes, slot directory, free space
//   - TablePage: maps Records to/from those raw bytes using a Schema

class TablePage {
public:
    /// Wraps an existing Page pointer. Does NOT own the page.
    explicit TablePage(Page* page);

    /// Inserts a record into the page.
    /// @param record The Record to insert
    /// @param schema The table schema for serialization
    /// @param[out] rid Set to the RecordID of the inserted record
    /// @return true if successful, false if page is full
    bool InsertRecord(const Record& record, const Schema& schema,
                      RecordID* rid);

    /// Retrieves a record from the page by slot_id.
    Record GetRecord(slot_id_t slot_id, const Schema& schema) const;

    /// Deletes the record at the given slot.
    /// @return true if successful
    bool DeleteRecord(slot_id_t slot_id);

    /// Updates the record at the given slot with new data.
    /// @return true if successful, false if new record is too large
    bool UpdateRecord(slot_id_t slot_id, const Record& record,
                      const Schema& schema);

    /// Returns the number of slots in this page (including deleted ones).
    uint16_t GetNumRecords() const;

    /// Returns the page_id of this page.
    page_id_t GetPageId() const;

    /// Returns/sets the next page in the table's page chain.
    page_id_t GetNextPageId() const;
    void SetNextPageId(page_id_t next);

    /// Returns true if the given slot has been deleted.
    bool IsSlotEmpty(slot_id_t slot_id) const;

private:
    Page* page_;  // Non-owning pointer
};

}  // namespace tinydb
