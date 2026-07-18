#pragma once

#include "tinydb/buffer/buffer_pool_manager.h"
#include "tinydb/catalog/catalog.h"
#include "tinydb/planner/plan_node.h"
#include "tinydb/storage/record.h"
#include "tinydb/utils/types.h"

#include <string>
#include <vector>

namespace tinydb {

// ============================================================================
// ExecutionResult — Output of query execution
// ============================================================================

struct ExecutionResult {
    std::vector<Record> rows;
    Schema output_schema;
    std::string message;   // For DDL: "Table created", "1 row inserted", etc.
    bool is_query;         // true for SELECT, false for DDL/DML
};

// ============================================================================
// ExecutionContext — Shared state for execution
// ============================================================================

struct ExecutionContext {
    Catalog* catalog;
    BufferPoolManager* bpm;
};

// ============================================================================
// Executor — Executes Logical Plan Nodes
// ============================================================================

class Executor {
public:
    explicit Executor(ExecutionContext& ctx);

    /// Executes a plan node tree and returns the result.
    ExecutionResult Execute(const PlanNode* plan);

private:
    ExecutionResult ExecuteSeqScan(const SeqScanNode* node);
    ExecutionResult ExecuteFilter(const FilterNode* node);
    ExecutionResult ExecuteProjection(const ProjectionNode* node);
    ExecutionResult ExecuteOrderBy(const OrderByNode* node);
    ExecutionResult ExecuteLimit(const LimitNode* node);
    ExecutionResult ExecuteAggregate(const AggregateNode* node);
    ExecutionResult ExecuteInsert(const InsertNode* node);
    ExecutionResult ExecuteUpdate(const UpdateNode* node);
    ExecutionResult ExecuteDelete(const DeleteNode* node);
    ExecutionResult ExecuteCreateTable(const CreateTableNode* node);
    ExecutionResult ExecuteDropTable(const DropTableNode* node);
    ExecutionResult ExecuteCreateIndex(const CreateIndexNode* node);

    ExecutionContext& ctx_;
};

}  // namespace tinydb
