#pragma once

#include "tinydb/buffer/buffer_pool_manager.h"
#include "tinydb/transaction/lock_manager.h"
#include "tinydb/transaction/log_manager.h"
#include "tinydb/transaction/transaction.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace tinydb {

// ============================================================================
// TransactionManager — Coordinates ACID Transactions
// ============================================================================
// Manages the lifecycle of transactions: BEGIN, COMMIT, ABORT.
//
// On COMMIT: Writes a COMMIT log record and flushes the WAL.
//   This guarantees durability — even if the system crashes immediately
//   after, the committed changes can be recovered from the log.
//
// On ABORT: Iterates the transaction's write set in reverse order,
//   undoing each modification to restore the pre-transaction state.

class TransactionManager {
public:
    TransactionManager(LogManager* log_mgr, LockManager* lock_mgr);

    /// Starts a new transaction. Returns a pointer to the Transaction object.
    Transaction* Begin();

    /// Commits the transaction. Writes COMMIT to WAL and flushes.
    void Commit(Transaction* txn);

    /// Aborts the transaction. Undoes all modifications using the write set.
    void Abort(Transaction* txn, BufferPoolManager* bpm);

private:
    LogManager* log_mgr_;
    LockManager* lock_mgr_;
    std::atomic<txn_id_t> next_txn_id_{0};
    std::unordered_map<txn_id_t, std::unique_ptr<Transaction>> active_txns_;
    std::mutex latch_;
};

}  // namespace tinydb
