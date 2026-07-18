#pragma once

#include "tinydb/catalog/catalog.h"
#include "tinydb/parser/ast.h"
#include "tinydb/planner/plan_node.h"

#include <memory>

namespace tinydb {

// ============================================================================
// Planner — Converts AST → Logical Query Plan
// ============================================================================

class Planner {
public:
    explicit Planner(Catalog* catalog);

    /// Converts a parsed SQL statement into a logical plan tree.
    std::unique_ptr<PlanNode> CreatePlan(std::unique_ptr<Statement> stmt);

private:
    std::unique_ptr<PlanNode> PlanSelect(std::unique_ptr<SelectStatement> stmt);
    std::unique_ptr<PlanNode> PlanInsert(std::unique_ptr<InsertStatement> stmt);
    std::unique_ptr<PlanNode> PlanDelete(std::unique_ptr<DeleteStatement> stmt);
    std::unique_ptr<PlanNode> PlanUpdate(std::unique_ptr<UpdateStatement> stmt);
    std::unique_ptr<PlanNode> PlanCreateTable(std::unique_ptr<CreateTableStatement> stmt);
    std::unique_ptr<PlanNode> PlanDropTable(std::unique_ptr<DropTableStatement> stmt);
    std::unique_ptr<PlanNode> PlanCreateIndex(std::unique_ptr<CreateIndexStatement> stmt);

    /// Checks if a SELECT column list contains aggregate functions
    bool HasAggregates(const std::vector<std::unique_ptr<Expression>>& cols) const;

    Catalog* catalog_;
};

}  // namespace tinydb
