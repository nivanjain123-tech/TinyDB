#pragma once

#include "tinydb/utils/types.h"

#include <cstdint>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

namespace tinydb {

// ============================================================================
// LogRecordType — Types of WAL log entries
// ============================================================================

enum class LogRecordType : uint8_t {
    BEGIN     = 0,
    COMMIT    = 1,
    ABORT     = 2,
    INSERT    = 3,
    DELETE_OP = 4,
    UPDATE    = 5
};

// ============================================================================
// LogRecord — A single entry in the write-ahead log
// ============================================================================

struct LogRecord {
    lsn_t lsn;
    txn_id_t txn_id;
    LogRecordType type;
    page_id_t page_id;
    slot_id_t slot_id;
    std::vector<char> old_data;  // For UNDO (delete, update)
    std::vector<char> new_data;  // For REDO (insert, update)
};

// ============================================================================
// LogManager — Write-Ahead Log for Durability
// ============================================================================
// The WAL ensures ACID durability: all modifications are logged to stable
// storage BEFORE the data pages are written. On crash recovery, the log
// can be replayed to restore committed transactions (REDO) and undo
// uncommitted ones (UNDO).
//
// Log record binary format:
//   [total_size:4][lsn:8][txn_id:4][type:1][page_id:4][slot_id:2]
//   [old_data_size:4][old_data:N][new_data_size:4][new_data:M]

class LogManager {
public:
    explicit LogManager(const std::string& log_file_path);
    ~LogManager();

    /// Serializes and appends a log record. Returns the assigned LSN.
    lsn_t AppendLog(const LogRecord& record);

    /// Flushes the log buffer to stable storage.
    void Flush();

    /// Returns the current (next available) LSN.
    lsn_t GetCurrentLSN() const;

private:
    std::string log_file_path_;
    std::ofstream log_file_;
    lsn_t current_lsn_;
    mutable std::mutex latch_;
};

}  // namespace tinydb
