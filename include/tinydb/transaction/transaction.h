#pragma once

#include "tinydb/utils/types.h"
#include "tinydb/storage/record.h"

#include <atomic>
#include <vector>

namespace tinydb {

// ============================================================================
// TransactionState
// ============================================================================

enum class TransactionState : uint8_t {
    GROWING,     // Transaction is acquiring locks and making modifications
    COMMITTED,   // Transaction has been committed
    ABORTED      // Transaction has been aborted
};

// ============================================================================
// WriteRecord — Undo information for a single modification
// ============================================================================

struct WriteRecord {
    enum class Type : uint8_t { INSERT, DELETE, UPDATE };

    Type type;
    page_id_t page_id;
    slot_id_t slot_id;
    Record old_value;   // Previous record data (for UNDO on DELETE/UPDATE)
    Schema schema;      // Schema at time of write (needed for re-serialization)
};

// ============================================================================
// Transaction — Represents a single ACID transaction
// ============================================================================
// Each transaction maintains a write set (undo log) that enables rollback.
// The write set is traversed in reverse order during ABORT to restore
// the database to its pre-transaction state.

class Transaction {
public:
    explicit Transaction(txn_id_t txn_id)
        : txn_id_(txn_id), state_(TransactionState::GROWING) {}

    txn_id_t GetTxnId() const { return txn_id_; }
    TransactionState GetState() const { return state_; }
    void SetState(TransactionState state) { state_ = state; }

    void AddWriteRecord(WriteRecord record) {
        write_set_.push_back(std::move(record));
    }

    const std::vector<WriteRecord>& GetWriteRecords() const {
        return write_set_;
    }

private:
    txn_id_t txn_id_;
    TransactionState state_;
    std::vector<WriteRecord> write_set_;
};

}  // namespace tinydb
