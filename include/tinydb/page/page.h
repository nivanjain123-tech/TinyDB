#pragma once

#include "tinydb/utils/types.h"

#include <cstring>

namespace tinydb {

// ============================================================================
// Page — Fixed-Size Slotted Page
// ============================================================================
// This is the fundamental unit of storage in TinyDB. Every piece of data
// on disk lives inside a 4 KB page. The slotted page design is used by
// PostgreSQL, MySQL InnoDB, and nearly every modern RDBMS.
//
// Layout:
//   ┌──────────────────────────────────────┐  byte 0
//   │ Header (HEADER_SIZE = 24 bytes)      │
//   ├──────────────────────────────────────┤  byte 24
//   │ Slot Directory (grows downward →)    │
//   │ Each slot: [offset:2][length:2]      │
//   ├──────────────────────────────────────┤
//   │          Free Space                  │
//   ├──────────────────────────────────────┤
//   │ Record Data (grows upward ←)         │
//   └──────────────────────────────────────┘  byte 4095
//
// Why slotted pages?
//   1. Variable-length records without external fragmentation
//   2. O(1) record access via slot_id (index into slot directory)
//   3. Records can be compacted without invalidating slot_ids
//   4. Slot directory provides indirection — indexes can reference
//      (page_id, slot_id) and the physical position can change
//
// The header stores metadata needed to manage the page's contents.
// We use memcpy (not reinterpret_cast) for reading/writing header fields
// to avoid undefined behavior from alignment violations.

class Page {
public:
    // ── Header layout constants ──────────────────────────────────────────
    // These define byte offsets into the raw page buffer for each field.
    static constexpr uint32_t OFFSET_PAGE_ID       = 0;   // 4 bytes
    static constexpr uint32_t OFFSET_NUM_RECORDS   = 4;   // 2 bytes
    static constexpr uint32_t OFFSET_FREE_SPACE_PTR = 6;  // 2 bytes
    static constexpr uint32_t OFFSET_NEXT_PAGE_ID  = 8;   // 4 bytes
    static constexpr uint32_t OFFSET_PREV_PAGE_ID  = 12;  // 4 bytes
    static constexpr uint32_t OFFSET_LSN           = 16;  // 8 bytes
    static constexpr uint32_t HEADER_SIZE          = 24;

    // Each slot directory entry: 2 bytes offset + 2 bytes length
    static constexpr uint32_t SLOT_SIZE = 4;

    // ── Constructors ─────────────────────────────────────────────────────

    /// Creates an empty page. Header fields are zeroed; page_id is INVALID.
    Page();

    /// Initializes the page for use with the given page_id.
    /// Sets free_space_ptr to PAGE_SIZE (data area starts at the end).
    void Init(page_id_t page_id);

    // ── Header accessors ─────────────────────────────────────────────────
    // Each getter/setter reads/writes directly into the raw byte buffer
    // using memcpy for portability (no alignment assumptions).

    page_id_t GetPageId() const;
    void SetPageId(page_id_t page_id);

    uint16_t GetNumRecords() const;
    void SetNumRecords(uint16_t count);

    /// The free space pointer marks where the next record data will be
    /// placed. It starts at PAGE_SIZE and grows downward (toward header).
    uint16_t GetFreeSpacePointer() const;
    void SetFreeSpacePointer(uint16_t ptr);

    page_id_t GetNextPageId() const;
    void SetNextPageId(page_id_t next);

    page_id_t GetPrevPageId() const;
    void SetPrevPageId(page_id_t prev);

    lsn_t GetLSN() const;
    void SetLSN(lsn_t lsn);

    // ── Record operations ────────────────────────────────────────────────

    /// Returns the total free bytes available for a new record + its slot.
    uint32_t GetFreeSpace() const;

    /// Inserts a record into the page.
    /// @param data Pointer to the serialized record bytes
    /// @param size Number of bytes in the record
    /// @return The slot_id assigned to this record, or throws if page full
    slot_id_t InsertRecord(const char* data, uint16_t size);

    /// Retrieves a record's data by slot_id.
    /// @param slot_id The slot index
    /// @param[out] size Set to the record's byte size
    /// @return Pointer to the record data within the page buffer
    const char* GetRecord(slot_id_t slot_id, uint16_t* size) const;

    /// Marks a record as deleted (sets slot length to 0).
    /// Does NOT compact the data area — free space is reclaimed lazily.
    void DeleteRecord(slot_id_t slot_id);

    /// Updates a record in-place if the new data fits in the old slot.
    /// If the new data is larger, the old record is deleted and a new one
    /// is inserted (which may fail if the page is full).
    /// @return true if update succeeded, false if page too full
    bool UpdateRecord(slot_id_t slot_id, const char* data, uint16_t size);

    /// Returns true if the given slot has been deleted (length == 0).
    bool IsSlotEmpty(slot_id_t slot_id) const;

    // ── Raw data access ──────────────────────────────────────────────────

    /// Returns a mutable pointer to the raw page buffer.
    /// Used by DiskManager for reading/writing entire pages.
    char* GetData();
    const char* GetData() const;

    /// Zeros the entire page buffer.
    void ResetMemory();

private:
    // ── Slot directory helpers ───────────────────────────────────────────
    // The slot directory starts immediately after the header and grows
    // forward. Slot i is at offset HEADER_SIZE + i * SLOT_SIZE.

    /// Returns the byte offset of the record data for slot slot_id.
    uint16_t GetSlotOffset(slot_id_t slot_id) const;

    /// Returns the byte length of the record for slot slot_id.
    uint16_t GetSlotLength(slot_id_t slot_id) const;

    /// Writes the offset and length for slot slot_id into the directory.
    void SetSlot(slot_id_t slot_id, uint16_t offset, uint16_t length);

    // ── Raw page buffer ──────────────────────────────────────────────────
    char data_[PAGE_SIZE];
};

}  // namespace tinydb
