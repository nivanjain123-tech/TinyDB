#include "tinydb/page/page.h"
#include "tinydb/utils/error.h"
#include "tinydb/utils/logger.h"

#include <cstring>
#include <stdexcept>

namespace tinydb {

// ============================================================================
// Constructor & Initialization
// ============================================================================

Page::Page() {
    ResetMemory();
}

void Page::Init(page_id_t page_id) {
    ResetMemory();
    SetPageId(page_id);
    SetNumRecords(0);
    // Free space pointer starts at the end of the page — record data grows
    // from the end toward the header/slot directory.
    SetFreeSpacePointer(static_cast<uint16_t>(PAGE_SIZE));
    SetNextPageId(INVALID_PAGE_ID);
    SetPrevPageId(INVALID_PAGE_ID);
    SetLSN(INVALID_LSN);
}

// ============================================================================
// Header Accessors — memcpy-based for portability
// ============================================================================
// We avoid reinterpret_cast to prevent undefined behavior when the page
// buffer isn't naturally aligned to the target type. memcpy is optimized
// to a single load/store on all modern compilers.

page_id_t Page::GetPageId() const {
    page_id_t val;
    std::memcpy(&val, data_ + OFFSET_PAGE_ID, sizeof(val));
    return val;
}

void Page::SetPageId(page_id_t page_id) {
    std::memcpy(data_ + OFFSET_PAGE_ID, &page_id, sizeof(page_id));
}

uint16_t Page::GetNumRecords() const {
    uint16_t val;
    std::memcpy(&val, data_ + OFFSET_NUM_RECORDS, sizeof(val));
    return val;
}

void Page::SetNumRecords(uint16_t count) {
    std::memcpy(data_ + OFFSET_NUM_RECORDS, &count, sizeof(count));
}

uint16_t Page::GetFreeSpacePointer() const {
    uint16_t val;
    std::memcpy(&val, data_ + OFFSET_FREE_SPACE_PTR, sizeof(val));
    return val;
}

void Page::SetFreeSpacePointer(uint16_t ptr) {
    std::memcpy(data_ + OFFSET_FREE_SPACE_PTR, &ptr, sizeof(ptr));
}

page_id_t Page::GetNextPageId() const {
    page_id_t val;
    std::memcpy(&val, data_ + OFFSET_NEXT_PAGE_ID, sizeof(val));
    return val;
}

void Page::SetNextPageId(page_id_t next) {
    std::memcpy(data_ + OFFSET_NEXT_PAGE_ID, &next, sizeof(next));
}

page_id_t Page::GetPrevPageId() const {
    page_id_t val;
    std::memcpy(&val, data_ + OFFSET_PREV_PAGE_ID, sizeof(val));
    return val;
}

void Page::SetPrevPageId(page_id_t prev) {
    std::memcpy(data_ + OFFSET_PREV_PAGE_ID, &prev, sizeof(prev));
}

lsn_t Page::GetLSN() const {
    lsn_t val;
    std::memcpy(&val, data_ + OFFSET_LSN, sizeof(val));
    return val;
}

void Page::SetLSN(lsn_t lsn) {
    std::memcpy(data_ + OFFSET_LSN, &lsn, sizeof(lsn));
}

// ============================================================================
// Free Space Calculation
// ============================================================================
// Free space = gap between the end of the slot directory and the start
// of record data.
//
//   [Header][Slot 0][Slot 1]...[Slot N]  <-- free -->  [Record data...]
//                                        ^             ^
//                  HEADER_SIZE + N*SLOT_SIZE     GetFreeSpacePointer()

uint32_t Page::GetFreeSpace() const {
    uint16_t num_records = GetNumRecords();
    uint32_t slot_end = HEADER_SIZE + static_cast<uint32_t>(num_records) * SLOT_SIZE;
    uint32_t data_start = GetFreeSpacePointer();

    if (data_start <= slot_end) {
        return 0;
    }
    return data_start - slot_end;
}

// ============================================================================
// Record Operations
// ============================================================================

slot_id_t Page::InsertRecord(const char* data, uint16_t size) {
    // We need space for the record data AND a new slot directory entry
    uint32_t required = static_cast<uint32_t>(size) + SLOT_SIZE;
    if (GetFreeSpace() < required) {
        throw StorageException("Page full: cannot insert record of size " +
                               std::to_string(size) + " bytes (free: " +
                               std::to_string(GetFreeSpace()) + ")");
    }

    // First, check if there's a deleted slot we can reuse
    uint16_t num_records = GetNumRecords();
    slot_id_t target_slot = num_records;  // Default: new slot at end
    bool reusing_slot = false;

    for (slot_id_t i = 0; i < num_records; ++i) {
        if (GetSlotLength(i) == 0) {
            target_slot = i;
            reusing_slot = true;
            break;
        }
    }

    // Place record data at the end of the data area (growing upward)
    uint16_t free_ptr = GetFreeSpacePointer();
    uint16_t record_offset = static_cast<uint16_t>(free_ptr - size);

    // Copy record data into the page
    std::memcpy(data_ + record_offset, data, size);

    // Update the slot directory
    SetSlot(target_slot, record_offset, size);

    // Update the free space pointer
    SetFreeSpacePointer(record_offset);

    // Update record count if we added a new slot (not reusing)
    if (!reusing_slot) {
        SetNumRecords(static_cast<uint16_t>(num_records + 1));
    }

    return target_slot;
}

const char* Page::GetRecord(slot_id_t slot_id, uint16_t* size) const {
    uint16_t num_records = GetNumRecords();
    if (slot_id >= num_records) {
        throw StorageException("Invalid slot_id " + std::to_string(slot_id) +
                               " (page has " + std::to_string(num_records) +
                               " slots)");
    }

    uint16_t length = GetSlotLength(slot_id);
    if (length == 0) {
        throw StorageException("Record at slot " + std::to_string(slot_id) +
                               " has been deleted");
    }

    uint16_t offset = GetSlotOffset(slot_id);
    if (size != nullptr) {
        *size = length;
    }
    return data_ + offset;
}

void Page::DeleteRecord(slot_id_t slot_id) {
    uint16_t num_records = GetNumRecords();
    if (slot_id >= num_records) {
        throw StorageException("Cannot delete: invalid slot_id " +
                               std::to_string(slot_id));
    }

    // Mark as deleted by setting length to 0.
    // We intentionally do NOT compact the data area here.
    // Rationale: Compaction is expensive (O(n) byte moves) and complicates
    // concurrent access. Instead, space from deleted records is reclaimed
    // when the page is rewritten during compaction or checkpoint.
    SetSlot(slot_id, GetSlotOffset(slot_id), 0);
}

bool Page::UpdateRecord(slot_id_t slot_id, const char* data, uint16_t size) {
    uint16_t num_records = GetNumRecords();
    if (slot_id >= num_records) {
        throw StorageException("Cannot update: invalid slot_id " +
                               std::to_string(slot_id));
    }

    uint16_t old_length = GetSlotLength(slot_id);
    uint16_t old_offset = GetSlotOffset(slot_id);

    // If new record fits in the old space, update in-place
    if (size <= old_length) {
        std::memcpy(data_ + old_offset, data, size);
        SetSlot(slot_id, old_offset, size);
        return true;
    }

    // New record is larger — delete old and try to insert at the end
    // of the data area. We keep the same slot_id for stability.
    uint32_t required = static_cast<uint32_t>(size);
    // Don't need extra SLOT_SIZE since we're reusing the existing slot

    // Check if there's enough free space (not counting the SLOT_SIZE
    // since the slot already exists)
    uint16_t free_ptr = GetFreeSpacePointer();
    uint32_t slot_end = HEADER_SIZE + static_cast<uint32_t>(num_records) * SLOT_SIZE;
    uint32_t available = (free_ptr > slot_end) ? (free_ptr - slot_end) : 0;

    if (available < required) {
        return false;  // Page doesn't have enough space
    }

    // Place the new record at the end of the data area
    uint16_t new_offset = static_cast<uint16_t>(free_ptr - size);
    std::memcpy(data_ + new_offset, data, size);
    SetSlot(slot_id, new_offset, size);
    SetFreeSpacePointer(new_offset);

    return true;
}

bool Page::IsSlotEmpty(slot_id_t slot_id) const {
    if (slot_id >= GetNumRecords()) return true;
    return GetSlotLength(slot_id) == 0;
}

// ============================================================================
// Raw Data Access
// ============================================================================

char* Page::GetData() { return data_; }
const char* Page::GetData() const { return data_; }

void Page::ResetMemory() {
    std::memset(data_, 0, PAGE_SIZE);
}

// ============================================================================
// Slot Directory Helpers
// ============================================================================
// Slot i lives at byte offset: HEADER_SIZE + i * SLOT_SIZE
// Each slot is 4 bytes: [offset:2 bytes][length:2 bytes]

uint16_t Page::GetSlotOffset(slot_id_t slot_id) const {
    uint32_t pos = HEADER_SIZE + static_cast<uint32_t>(slot_id) * SLOT_SIZE;
    uint16_t val;
    std::memcpy(&val, data_ + pos, sizeof(val));
    return val;
}

uint16_t Page::GetSlotLength(slot_id_t slot_id) const {
    uint32_t pos = HEADER_SIZE + static_cast<uint32_t>(slot_id) * SLOT_SIZE + 2;
    uint16_t val;
    std::memcpy(&val, data_ + pos, sizeof(val));
    return val;
}

void Page::SetSlot(slot_id_t slot_id, uint16_t offset, uint16_t length) {
    uint32_t pos = HEADER_SIZE + static_cast<uint32_t>(slot_id) * SLOT_SIZE;
    std::memcpy(data_ + pos, &offset, sizeof(offset));
    std::memcpy(data_ + pos + 2, &length, sizeof(length));
}

}  // namespace tinydb
