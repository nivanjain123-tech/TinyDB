#include "tinydb/transaction/transaction_manager.h"
#include "tinydb/storage/table_page.h"
#include "tinydb/utils/error.h"
#include "tinydb/utils/logger.h"

namespace tinydb {

TransactionManager::TransactionManager(LogManager* log_mgr, LockManager* lock_mgr)
    : log_mgr_(log_mgr), lock_mgr_(lock_mgr) {}

Transaction* TransactionManager::Begin() {
    std::lock_guard<std::mutex> lock(latch_);

    txn_id_t txn_id = next_txn_id_++;
    auto txn = std::make_unique<Transaction>(txn_id);
    Transaction* txn_ptr = txn.get();
    active_txns_[txn_id] = std::move(txn);

    // Write BEGIN log record
    LogRecord log_rec;
    log_rec.txn_id = txn_id;
    log_rec.type = LogRecordType::BEGIN;
    log_rec.page_id = INVALID_PAGE_ID;
    log_rec.slot_id = 0;
    log_mgr_->AppendLog(log_rec);

    LOG_DEBUG("Transaction " + std::to_string(txn_id) + " started");
    return txn_ptr;
}

void TransactionManager::Commit(Transaction* txn) {
    std::lock_guard<std::mutex> lock(latch_);

    // Write COMMIT log record
    LogRecord log_rec;
    log_rec.txn_id = txn->GetTxnId();
    log_rec.type = LogRecordType::COMMIT;
    log_rec.page_id = INVALID_PAGE_ID;
    log_rec.slot_id = 0;
    log_mgr_->AppendLog(log_rec);

    // Force flush the WAL — this is the commit point.
    // The transaction is durable once the COMMIT record hits stable storage.
    log_mgr_->Flush();

    txn->SetState(TransactionState::COMMITTED);
    txn_id_t tid = txn->GetTxnId();
    active_txns_.erase(tid);

    LOG_DEBUG("Transaction " + std::to_string(tid) + " committed");
}

void TransactionManager::Abort(Transaction* txn, BufferPoolManager* bpm) {
    std::lock_guard<std::mutex> lock(latch_);

    // Undo all writes in reverse order (LIFO) to restore pre-transaction state
    const auto& write_set = txn->GetWriteRecords();
    for (auto it = write_set.rbegin(); it != write_set.rend(); ++it) {
        const WriteRecord& wr = *it;

        Page* page = bpm->FetchPage(wr.page_id);
        if (!page) continue;

        TablePage tp(page);

        switch (wr.type) {
            case WriteRecord::Type::INSERT:
                // Undo INSERT: delete the record
                tp.DeleteRecord(wr.slot_id);
                break;

            case WriteRecord::Type::DELETE:
                // Undo DELETE: re-insert the old record
                // Note: This may not restore to the exact same slot
                {
                    RecordID rid;
                    tp.InsertRecord(wr.old_value, wr.schema, &rid);
                }
                break;

            case WriteRecord::Type::UPDATE:
                // Undo UPDATE: restore the old value
                tp.UpdateRecord(wr.slot_id, wr.old_value, wr.schema);
                break;
        }

        bpm->UnpinPage(wr.page_id, true);
    }

    // Write ABORT log record
    LogRecord log_rec;
    log_rec.txn_id = txn->GetTxnId();
    log_rec.type = LogRecordType::ABORT;
    log_rec.page_id = INVALID_PAGE_ID;
    log_rec.slot_id = 0;
    log_mgr_->AppendLog(log_rec);

    txn->SetState(TransactionState::ABORTED);
    txn_id_t tid = txn->GetTxnId();
    active_txns_.erase(tid);

    LOG_DEBUG("Transaction " + std::to_string(tid) + " aborted");
}

}  // namespace tinydb
