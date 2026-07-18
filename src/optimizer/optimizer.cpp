#include "tinydb/optimizer/optimizer.h"
#include "tinydb/utils/logger.h"

namespace tinydb {

Optimizer::Optimizer(Catalog* catalog) : catalog_(catalog) {}

std::unique_ptr<PlanNode> Optimizer::Optimize(std::unique_ptr<PlanNode> plan) {
    // Apply optimization rules in sequence.
    // Each rule transforms the plan tree and returns the (possibly modified) root.
    plan = PushDownSelection(std::move(plan));
    plan = SelectIndexScan(std::move(plan));
    return plan;
}

// ============================================================================
// Rule 1: Selection Pushdown
// ============================================================================
// If a FilterNode sits directly above a SeqScanNode, merge the filter's
// predicate into the SeqScanNode. This way, the scan evaluates the predicate
// while reading rows, avoiding materializing rows that will be discarded.
//
// Before:  Filter(predicate) → SeqScan(table)
// After:   SeqScan(table, predicate)
//
// This is a textbook optimization taught in every database course.

std::unique_ptr<PlanNode> Optimizer::PushDownSelection(
        std::unique_ptr<PlanNode> plan) {
    if (!plan) return plan;

    if (plan->GetType() == PlanNodeType::FILTER) {
        auto* filter = static_cast<FilterNode*>(plan.get());

        // Check if the child is a SeqScan
        if (!filter->GetChildren().empty() &&
            filter->GetChildren()[0]->GetType() == PlanNodeType::SEQ_SCAN) {

            // Take the predicate from the filter and give it to the scan
            auto predicate = filter->TakePredicate();

            // Extract the child SeqScanNode
            // We need to move it out of the filter's children
            auto& children = const_cast<std::vector<std::unique_ptr<PlanNode>>&>(
                filter->GetChildren());
            auto scan = std::move(children[0]);

            auto* seq_scan = static_cast<SeqScanNode*>(scan.get());
            if (predicate) {
                seq_scan->SetPredicate(std::move(predicate));
                LOG_DEBUG("Optimizer: pushed filter predicate into sequential scan");
            }

            return scan;  // Return the scan directly, removing the filter node
        }
    }

    // Recursively optimize children
    // We need a mutable reference to children, which requires const_cast
    // since GetChildren() returns const&. This is safe because we own the plan.
    auto& children = const_cast<std::vector<std::unique_ptr<PlanNode>>&>(
        plan->GetChildren());
    for (auto& child : children) {
        child = PushDownSelection(std::move(child));
    }

    return plan;
}

// ============================================================================
// Rule 2: Index Scan Selection
// ============================================================================
// If a SeqScanNode has an equality predicate (column = value) and an index
// exists on that column, replace the SeqScan with an IndexScan.
//
// Before:  SeqScan(table, predicate: col = val)   → O(N)
// After:   IndexScan(table, index, val)           → O(log N) for B+ tree
//
// We only handle simple equality predicates for now.

std::unique_ptr<PlanNode> Optimizer::SelectIndexScan(
        std::unique_ptr<PlanNode> plan) {
    if (!plan) return plan;

    if (plan->GetType() == PlanNodeType::SEQ_SCAN) {
        auto* scan = static_cast<SeqScanNode*>(plan.get());
        const Expression* pred = scan->GetPredicate();

        // Check if it's a simple equality: column = literal
        if (pred) {
            auto* binary = dynamic_cast<const BinaryExpression*>(pred);
            if (binary && binary->op == "=") {
                auto* col = dynamic_cast<const ColumnExpression*>(binary->left.get());
                auto* lit = dynamic_cast<const LiteralExpression*>(binary->right.get());

                // Also check the reverse: literal = column
                if (!col) {
                    col = dynamic_cast<const ColumnExpression*>(binary->right.get());
                    lit = dynamic_cast<const LiteralExpression*>(binary->left.get());
                }

                if (col && lit) {
                    // Check if an index exists for this column
                    IndexInfo* idx = catalog_->GetIndexForColumn(
                        scan->GetTableName(), col->column_name);

                    if (idx) {
                        LOG_INFO("Optimizer: using index '" + idx->name +
                                 "' for lookup on " + col->column_name);

                        // Create a literal expression for the key value
                        auto key_expr = std::make_unique<LiteralExpression>(lit->value);

                        return std::make_unique<IndexScanNode>(
                            scan->GetTableName(), idx->name,
                            scan->GetSchema(), std::move(key_expr));
                    }
                }
            }
        }
    }

    // Recurse into children
    auto& children = const_cast<std::vector<std::unique_ptr<PlanNode>>&>(
        plan->GetChildren());
    for (auto& child : children) {
        child = SelectIndexScan(std::move(child));
    }

    return plan;
}

}  // namespace tinydb
