#include "tinydb/storage/table_page.h"
#include "tinydb/utils/error.h"

#include <vector>

namespace tinydb {

// ============================================================================
// Constructor
// ============================================================================

TablePage::TablePage(Page* page) : page_(page) {
    if (page_ == nullptr) {
        throw StorageException("TablePage created with null Page pointer");
    }
}

// ============================================================================
// Record Operations
// ============================================================================

bool TablePage::InsertRecord(const Record& record, const Schema& schema,
                             RecordID* rid) {
    // Compute serialized size first to check if it fits
    uint32_t record_size = Record::ComputeSize(record, schema);

    // Check if page has enough space (record data + potential new slot entry)
    uint32_t required = record_size + Page::SLOT_SIZE;
    if (page_->GetFreeSpace() < required) {
        return false;  // Page full — caller should try another page
    }

    // Serialize the record into a temporary buffer
    // Using a stack buffer capped at PAGE_SIZE is safe since records
    // must fit within a single page by design.
    std::vector<char> buffer(record_size);
    Record::Serialize(record, schema, buffer.data());

    // Insert the serialized bytes into the page
    slot_id_t slot_id = page_->InsertRecord(buffer.data(),
                                             static_cast<uint16_t>(record_size));

    if (rid != nullptr) {
        rid->page_id = page_->GetPageId();
        rid->slot_id = slot_id;
    }

    return true;
}

Record TablePage::GetRecord(slot_id_t slot_id, const Schema& schema) const {
    uint16_t size = 0;
    const char* data = page_->GetRecord(slot_id, &size);
    return Record::Deserialize(data, schema);
}

bool TablePage::DeleteRecord(slot_id_t slot_id) {
    page_->DeleteRecord(slot_id);
    return true;
}

bool TablePage::UpdateRecord(slot_id_t slot_id, const Record& record,
                             const Schema& schema) {
    uint32_t record_size = Record::ComputeSize(record, schema);
    std::vector<char> buffer(record_size);
    Record::Serialize(record, schema, buffer.data());

    return page_->UpdateRecord(slot_id, buffer.data(),
                                static_cast<uint16_t>(record_size));
}

// ============================================================================
// Accessors
// ============================================================================

uint16_t TablePage::GetNumRecords() const { return page_->GetNumRecords(); }
page_id_t TablePage::GetPageId() const { return page_->GetPageId(); }
page_id_t TablePage::GetNextPageId() const { return page_->GetNextPageId(); }
void TablePage::SetNextPageId(page_id_t next) { page_->SetNextPageId(next); }
bool TablePage::IsSlotEmpty(slot_id_t slot_id) const { return page_->IsSlotEmpty(slot_id); }

}  // namespace tinydb
