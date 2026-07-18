#include "tinydb/transaction/log_manager.h"
#include "tinydb/utils/error.h"
#include "tinydb/utils/logger.h"

#include <cstring>

namespace tinydb {

LogManager::LogManager(const std::string& log_file_path)
    : log_file_path_(log_file_path), current_lsn_(1) {

    log_file_.open(log_file_path_,
                   std::ios::out | std::ios::binary | std::ios::app);

    if (!log_file_.is_open()) {
        throw TransactionException("Cannot open WAL file: " + log_file_path_);
    }

    LOG_INFO("WAL initialized: " + log_file_path_);
}

LogManager::~LogManager() {
    if (log_file_.is_open()) {
        log_file_.flush();
        log_file_.close();
    }
}

// ============================================================================
// AppendLog — Serialize and write a log record
// ============================================================================
// Binary format per record:
//   [total_size:4] [lsn:8] [txn_id:4] [type:1] [page_id:4] [slot_id:2]
//   [old_data_size:4] [old_data:N] [new_data_size:4] [new_data:M]

lsn_t LogManager::AppendLog(const LogRecord& record) {
    std::lock_guard<std::mutex> lock(latch_);

    lsn_t assigned_lsn = current_lsn_++;

    // Calculate total record size
    uint32_t old_size = static_cast<uint32_t>(record.old_data.size());
    uint32_t new_size = static_cast<uint32_t>(record.new_data.size());
    uint32_t total_size = sizeof(lsn_t) + sizeof(txn_id_t) + sizeof(uint8_t) +
                          sizeof(page_id_t) + sizeof(slot_id_t) +
                          sizeof(uint32_t) + old_size +
                          sizeof(uint32_t) + new_size;

    // Write total size header
    log_file_.write(reinterpret_cast<const char*>(&total_size), sizeof(total_size));

    // Write fields
    log_file_.write(reinterpret_cast<const char*>(&assigned_lsn), sizeof(assigned_lsn));
    log_file_.write(reinterpret_cast<const char*>(&record.txn_id), sizeof(record.txn_id));
    auto type_byte = static_cast<uint8_t>(record.type);
    log_file_.write(reinterpret_cast<const char*>(&type_byte), sizeof(type_byte));
    log_file_.write(reinterpret_cast<const char*>(&record.page_id), sizeof(record.page_id));
    log_file_.write(reinterpret_cast<const char*>(&record.slot_id), sizeof(record.slot_id));

    // Write old data
    log_file_.write(reinterpret_cast<const char*>(&old_size), sizeof(old_size));
    if (old_size > 0) {
        log_file_.write(record.old_data.data(), old_size);
    }

    // Write new data
    log_file_.write(reinterpret_cast<const char*>(&new_size), sizeof(new_size));
    if (new_size > 0) {
        log_file_.write(record.new_data.data(), new_size);
    }

    if (!log_file_.good()) {
        throw TransactionException("Failed to write WAL record");
    }

    return assigned_lsn;
}

void LogManager::Flush() {
    std::lock_guard<std::mutex> lock(latch_);
    log_file_.flush();
}

lsn_t LogManager::GetCurrentLSN() const {
    std::lock_guard<std::mutex> lock(latch_);
    return current_lsn_;
}

}  // namespace tinydb
