#pragma once

#include "tinydb/catalog/catalog.h"
#include "tinydb/planner/plan_node.h"

#include <memory>

namespace tinydb {

// ============================================================================
// Optimizer — Rule-Based Query Optimizer
// ============================================================================
// Transforms a logical plan tree to improve execution performance.
//
// Design decision: Rule-based (not cost-based). A cost-based optimizer
// requires maintaining statistics (row counts, histograms, selectivity
// estimates), which adds significant complexity. Our rule-based approach
// still demonstrates the key optimization concepts:
//
// Rule 1: Selection Pushdown — push predicates closer to scan nodes
//   to reduce the number of rows flowing through the plan tree.
//   Complexity improvement: from O(N) rows at filter to O(selectivity * N)
//
// Rule 2: Index Scan Selection — replace SeqScan+Filter with IndexScan
//   when an index exists on the filtered column.
//   Complexity improvement: from O(N) to O(log N) for B+ tree lookups

class Optimizer {
public:
    explicit Optimizer(Catalog* catalog);

    /// Applies optimization rules to the plan and returns the optimized plan.
    std::unique_ptr<PlanNode> Optimize(std::unique_ptr<PlanNode> plan);

private:
    /// Pushes FilterNode predicates into SeqScanNode.
    std::unique_ptr<PlanNode> PushDownSelection(std::unique_ptr<PlanNode> plan);

    /// Replaces SeqScan with IndexScan when an index exists.
    std::unique_ptr<PlanNode> SelectIndexScan(std::unique_ptr<PlanNode> plan);

    Catalog* catalog_;
};

}  // namespace tinydb
