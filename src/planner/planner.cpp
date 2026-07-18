#include "tinydb/planner/planner.h"
#include "tinydb/utils/error.h"

namespace tinydb {

Planner::Planner(Catalog* catalog) : catalog_(catalog) {}

// ============================================================================
// CreatePlan — Statement Dispatch
// ============================================================================

std::unique_ptr<PlanNode> Planner::CreatePlan(std::unique_ptr<Statement> stmt) {
    if (auto* s = dynamic_cast<SelectStatement*>(stmt.get())) {
        stmt.release();
        return PlanSelect(std::unique_ptr<SelectStatement>(s));
    }
    if (auto* s = dynamic_cast<InsertStatement*>(stmt.get())) {
        stmt.release();
        return PlanInsert(std::unique_ptr<InsertStatement>(s));
    }
    if (auto* s = dynamic_cast<DeleteStatement*>(stmt.get())) {
        stmt.release();
        return PlanDelete(std::unique_ptr<DeleteStatement>(s));
    }
    if (auto* s = dynamic_cast<UpdateStatement*>(stmt.get())) {
        stmt.release();
        return PlanUpdate(std::unique_ptr<UpdateStatement>(s));
    }
    if (auto* s = dynamic_cast<CreateTableStatement*>(stmt.get())) {
        stmt.release();
        return PlanCreateTable(std::unique_ptr<CreateTableStatement>(s));
    }
    if (auto* s = dynamic_cast<DropTableStatement*>(stmt.get())) {
        stmt.release();
        return PlanDropTable(std::unique_ptr<DropTableStatement>(s));
    }
    if (auto* s = dynamic_cast<CreateIndexStatement*>(stmt.get())) {
        stmt.release();
        return PlanCreateIndex(std::unique_ptr<CreateIndexStatement>(s));
    }
    if (dynamic_cast<BeginStatement*>(stmt.get()) ||
        dynamic_cast<CommitStatement*>(stmt.get()) ||
        dynamic_cast<RollbackStatement*>(stmt.get())) {
        throw ExecutionException("Transaction statements handled directly");
    }

    throw ExecutionException("Unknown statement type");
}

// ============================================================================
// PlanSelect — Build plan bottom-up: Scan → Filter → Aggregate/Project → Sort → Limit
// ============================================================================

std::unique_ptr<PlanNode> Planner::PlanSelect(std::unique_ptr<SelectStatement> stmt) {
    TableInfo* table = catalog_->GetTable(stmt->from_table);
    if (table == nullptr) {
        throw ExecutionException("Table '" + stmt->from_table + "' does not exist");
    }

    const Schema* schema = &table->schema;

    auto plan = std::make_unique<SeqScanNode>(stmt->from_table, schema);

    std::unique_ptr<PlanNode> current = std::move(plan);
    if (stmt->where_clause) {
        auto filter = std::make_unique<FilterNode>(std::move(stmt->where_clause));
        filter->AddChild(std::move(current));
        current = std::move(filter);
    }

    if (!stmt->select_all) {
        bool has_agg = HasAggregates(stmt->columns);
        if (has_agg) {
            auto agg = std::make_unique<AggregateNode>(std::move(stmt->columns));
            agg->AddChild(std::move(current));
            current = std::move(agg);
        } else {
            auto proj = std::make_unique<ProjectionNode>(std::move(stmt->columns));
            proj->AddChild(std::move(current));
            current = std::move(proj);
        }
    }

    if (!stmt->order_by.empty()) {
        auto order = std::make_unique<OrderByNode>(std::move(stmt->order_by));
        order->AddChild(std::move(current));
        current = std::move(order);
    }

    if (stmt->limit.has_value()) {
        auto limit = std::make_unique<LimitNode>(stmt->limit.value());
        limit->AddChild(std::move(current));
        current = std::move(limit);
    }

    return current;
}

// ============================================================================
// DML Plan Builders
// ============================================================================

std::unique_ptr<PlanNode> Planner::PlanInsert(std::unique_ptr<InsertStatement> stmt) {
    TableInfo* table = catalog_->GetTable(stmt->table_name);
    if (table == nullptr) {
        throw ExecutionException("Table '" + stmt->table_name + "' does not exist");
    }

    return std::make_unique<InsertNode>(
        stmt->table_name, &table->schema, std::move(stmt->values));
}

std::unique_ptr<PlanNode> Planner::PlanDelete(std::unique_ptr<DeleteStatement> stmt) {
    TableInfo* table = catalog_->GetTable(stmt->table_name);
    if (table == nullptr) {
        throw ExecutionException("Table '" + stmt->table_name + "' does not exist");
    }

    return std::make_unique<DeleteNode>(
        stmt->table_name, &table->schema, std::move(stmt->where_clause));
}

std::unique_ptr<PlanNode> Planner::PlanUpdate(std::unique_ptr<UpdateStatement> stmt) {
    TableInfo* table = catalog_->GetTable(stmt->table_name);
    if (table == nullptr) {
        throw ExecutionException("Table '" + stmt->table_name + "' does not exist");
    }

    return std::make_unique<UpdateNode>(
        stmt->table_name, &table->schema,
        std::move(stmt->assignments), std::move(stmt->where_clause));
}

// ============================================================================
// DDL Plan Builders
// ============================================================================

std::unique_ptr<PlanNode> Planner::PlanCreateTable(std::unique_ptr<CreateTableStatement> stmt) {
    return std::make_unique<CreateTableNode>(stmt->table_name, std::move(stmt->columns));
}

std::unique_ptr<PlanNode> Planner::PlanDropTable(std::unique_ptr<DropTableStatement> stmt) {
    return std::make_unique<DropTableNode>(stmt->table_name);
}

std::unique_ptr<PlanNode> Planner::PlanCreateIndex(std::unique_ptr<CreateIndexStatement> stmt) {
    return std::make_unique<CreateIndexNode>(
        stmt->index_name, stmt->table_name, stmt->column_name);
}

// ============================================================================
// Helpers
// ============================================================================

bool Planner::HasAggregates(const std::vector<std::unique_ptr<Expression>>& cols) const {
    for (const auto& col : cols) {
        if (dynamic_cast<const AggregateExpression*>(col.get())) {
            return true;
        }
    }
    return false;
}

}  // namespace tinydb
