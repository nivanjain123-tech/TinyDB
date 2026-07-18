#include "tinydb/executor/executor.h"
#include "tinydb/executor/expression_evaluator.h"
#include "tinydb/storage/table_page.h"
#include "tinydb/utils/error.h"
#include "tinydb/utils/logger.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace tinydb {

Executor::Executor(ExecutionContext& ctx) : ctx_(ctx) {}

// ============================================================================
// Execute — Plan Node Dispatch
// ============================================================================

ExecutionResult Executor::Execute(const PlanNode* plan) {
    if (!plan) throw ExecutionException("Null plan node");

    switch (plan->GetType()) {
        case PlanNodeType::SEQ_SCAN:
            return ExecuteSeqScan(static_cast<const SeqScanNode*>(plan));
        case PlanNodeType::FILTER:
            return ExecuteFilter(static_cast<const FilterNode*>(plan));
        case PlanNodeType::PROJECTION:
            return ExecuteProjection(static_cast<const ProjectionNode*>(plan));
        case PlanNodeType::ORDER_BY:
            return ExecuteOrderBy(static_cast<const OrderByNode*>(plan));
        case PlanNodeType::LIMIT:
            return ExecuteLimit(static_cast<const LimitNode*>(plan));
        case PlanNodeType::AGGREGATE:
            return ExecuteAggregate(static_cast<const AggregateNode*>(plan));
        case PlanNodeType::INSERT:
            return ExecuteInsert(static_cast<const InsertNode*>(plan));
        case PlanNodeType::UPDATE:
            return ExecuteUpdate(static_cast<const UpdateNode*>(plan));
        case PlanNodeType::DELETE_OP:
            return ExecuteDelete(static_cast<const DeleteNode*>(plan));
        case PlanNodeType::CREATE_TABLE:
            return ExecuteCreateTable(static_cast<const CreateTableNode*>(plan));
        case PlanNodeType::DROP_TABLE:
            return ExecuteDropTable(static_cast<const DropTableNode*>(plan));
        case PlanNodeType::CREATE_INDEX:
            return ExecuteCreateIndex(static_cast<const CreateIndexNode*>(plan));
        default:
            throw ExecutionException("Unknown plan node type");
    }
}

// ============================================================================
// Sequential Scan — Iterate all records in a table's page chain
// ============================================================================

ExecutionResult Executor::ExecuteSeqScan(const SeqScanNode* node) {
    TableInfo* table = ctx_.catalog->GetTable(node->GetTableName());
    if (!table) throw ExecutionException("Table not found: " + node->GetTableName());

    const Schema& schema = table->schema;
    ExecutionResult result;
    result.is_query = true;
    result.output_schema = schema;

    // Walk the page chain starting from the first page
    page_id_t current_page_id = table->first_page_id;

    while (current_page_id != INVALID_PAGE_ID) {
        Page* page = ctx_.bpm->FetchPage(current_page_id);
        if (!page) throw ExecutionException("Failed to fetch page");

        TablePage tp(page);
        uint16_t num_slots = tp.GetNumRecords();

        for (slot_id_t slot = 0; slot < num_slots; ++slot) {
            if (tp.IsSlotEmpty(slot)) continue;

            Record record = tp.GetRecord(slot, schema);

            // Apply predicate if present (after pushdown)
            if (node->GetPredicate()) {
                Value pred_result = ExpressionEvaluator::Evaluate(
                    *node->GetPredicate(), record, schema);
                if (!ExpressionEvaluator::ValueToBool(pred_result)) {
                    continue;  // Skip rows that don't match
                }
            }

            result.rows.push_back(std::move(record));
        }

        page_id_t next = tp.GetNextPageId();
        ctx_.bpm->UnpinPage(current_page_id, false);
        current_page_id = next;
    }

    return result;
}

// ============================================================================
// Filter — Evaluate predicate on each row from child
// ============================================================================

ExecutionResult Executor::ExecuteFilter(const FilterNode* node) {
    if (node->GetChildren().empty()) {
        throw ExecutionException("Filter node has no child");
    }

    auto child_result = Execute(node->GetChildren()[0].get());

    if (!node->GetPredicate()) return child_result;  // No predicate, pass through

    ExecutionResult result;
    result.is_query = true;
    result.output_schema = child_result.output_schema;

    for (auto& row : child_result.rows) {
        Value pred = ExpressionEvaluator::Evaluate(
            *node->GetPredicate(), row, child_result.output_schema);
        if (ExpressionEvaluator::ValueToBool(pred)) {
            result.rows.push_back(std::move(row));
        }
    }

    return result;
}

// ============================================================================
// Projection — Evaluate expressions to produce output columns
// ============================================================================

ExecutionResult Executor::ExecuteProjection(const ProjectionNode* node) {
    if (node->GetChildren().empty()) {
        throw ExecutionException("Projection node has no child");
    }

    auto child_result = Execute(node->GetChildren()[0].get());

    if (node->GetColumns().empty()) return child_result;  // SELECT * path

    // Build output schema from projection expressions
    std::vector<Column> out_cols;
    for (const auto& expr : node->GetColumns()) {
        if (auto* col = dynamic_cast<const ColumnExpression*>(expr.get())) {
            int idx = child_result.output_schema.GetColumnIndex(col->column_name);
            if (idx >= 0) {
                out_cols.push_back(child_result.output_schema.GetColumn(
                    static_cast<size_t>(idx)));
            } else {
                out_cols.push_back(Column{col->column_name, DataType::TEXT, 0});
            }
        } else {
            out_cols.push_back(Column{"expr", DataType::TEXT, 0});
        }
    }

    ExecutionResult result;
    result.is_query = true;
    result.output_schema = Schema(out_cols);

    for (const auto& row : child_result.rows) {
        std::vector<Value> vals;
        for (const auto& expr : node->GetColumns()) {
            vals.push_back(ExpressionEvaluator::Evaluate(
                *expr, row, child_result.output_schema));
        }
        result.rows.emplace_back(std::move(vals));
    }

    return result;
}

// ============================================================================
// ORDER BY — Sort result set
// ============================================================================

ExecutionResult Executor::ExecuteOrderBy(const OrderByNode* node) {
    if (node->GetChildren().empty()) {
        throw ExecutionException("OrderBy node has no child");
    }

    auto result = Execute(node->GetChildren()[0].get());
    const auto& sort_keys = node->GetSortKeys();
    const Schema& schema = result.output_schema;

    std::sort(result.rows.begin(), result.rows.end(),
        [&](const Record& a, const Record& b) {
            for (const auto& key : sort_keys) {
                int col_idx = schema.GetColumnIndex(key.column_name);
                if (col_idx < 0) continue;

                int cmp = ExpressionEvaluator::CompareValues(
                    a.GetValue(static_cast<size_t>(col_idx)),
                    b.GetValue(static_cast<size_t>(col_idx)));

                if (cmp != 0) {
                    return key.ascending ? (cmp < 0) : (cmp > 0);
                }
            }
            return false;  // Equal rows maintain original order
        });

    return result;
}

// ============================================================================
// LIMIT — Truncate result set
// ============================================================================

ExecutionResult Executor::ExecuteLimit(const LimitNode* node) {
    if (node->GetChildren().empty()) {
        throw ExecutionException("Limit node has no child");
    }

    auto result = Execute(node->GetChildren()[0].get());
    int64_t limit = node->GetCount();

    if (limit >= 0 && static_cast<size_t>(limit) < result.rows.size()) {
        result.rows.resize(static_cast<size_t>(limit));
    }

    return result;
}

// ============================================================================
// Aggregate — Compute COUNT, MIN, MAX, AVG, SUM
// ============================================================================

ExecutionResult Executor::ExecuteAggregate(const AggregateNode* node) {
    if (node->GetChildren().empty()) {
        throw ExecutionException("Aggregate node has no child");
    }

    auto child_result = Execute(node->GetChildren()[0].get());
    const auto& agg_exprs = node->GetAggregates();

    // If no aggregate expressions specified, return child result
    // (This happens when the planner creates an empty AggregateNode)
    if (agg_exprs.empty()) return child_result;

    // Compute each aggregate over all rows
    std::vector<Value> agg_values;
    std::vector<Column> agg_cols;

    for (const auto& expr : agg_exprs) {
        auto* agg = dynamic_cast<const AggregateExpression*>(expr.get());
        if (!agg) {
            throw ExecutionException("Non-aggregate in aggregate node");
        }

        Value result_val;
        std::string col_name = AggFuncToString(agg->func);

        switch (agg->func) {
            case AggFunc::COUNT:
                result_val = Value{static_cast<int64_t>(child_result.rows.size())};
                agg_cols.push_back(Column{col_name, DataType::INTEGER, 0});
                break;

            case AggFunc::MIN:
            case AggFunc::MAX: {
                if (child_result.rows.empty() || !agg->arg) {
                    result_val = Value{std::monostate{}};
                } else {
                    result_val = ExpressionEvaluator::Evaluate(
                        *agg->arg, child_result.rows[0],
                        child_result.output_schema);
                    for (size_t i = 1; i < child_result.rows.size(); ++i) {
                        Value v = ExpressionEvaluator::Evaluate(
                            *agg->arg, child_result.rows[i],
                            child_result.output_schema);
                        if (IsNull(v)) continue;
                        int cmp = ExpressionEvaluator::CompareValues(v, result_val);
                        if ((agg->func == AggFunc::MIN && cmp < 0) ||
                            (agg->func == AggFunc::MAX && cmp > 0)) {
                            result_val = v;
                        }
                    }
                }
                agg_cols.push_back(Column{col_name, DataType::DOUBLE, 0});
                break;
            }

            case AggFunc::AVG:
            case AggFunc::SUM: {
                double sum = 0.0;
                int64_t count = 0;
                for (const auto& row : child_result.rows) {
                    if (!agg->arg) continue;
                    Value v = ExpressionEvaluator::Evaluate(
                        *agg->arg, row, child_result.output_schema);
                    if (IsNull(v)) continue;
                    if (std::holds_alternative<int64_t>(v))
                        sum += static_cast<double>(std::get<int64_t>(v));
                    else if (std::holds_alternative<double>(v))
                        sum += std::get<double>(v);
                    count++;
                }
                if (agg->func == AggFunc::AVG) {
                    result_val = count > 0
                        ? Value{sum / static_cast<double>(count)}
                        : Value{std::monostate{}};
                } else {
                    result_val = Value{sum};
                }
                agg_cols.push_back(Column{col_name, DataType::DOUBLE, 0});
                break;
            }
        }
        agg_values.push_back(std::move(result_val));
    }

    ExecutionResult result;
    result.is_query = true;
    result.output_schema = Schema(agg_cols);
    result.rows.emplace_back(std::move(agg_values));
    return result;
}

// ============================================================================
// INSERT — Add records to a table
// ============================================================================

ExecutionResult Executor::ExecuteInsert(const InsertNode* node) {
    TableInfo* table = ctx_.catalog->GetTable(node->GetTableName());
    if (!table) throw ExecutionException("Table not found");

    const Schema& schema = table->schema;
    int64_t inserted = 0;

    for (const auto& value_list : node->GetValues()) {
        // Evaluate each expression to get the record values
        std::vector<Value> values;
        Record dummy(std::vector<Value>{});  // Empty record for literal evaluation
        for (const auto& expr : value_list) {
            values.push_back(ExpressionEvaluator::Evaluate(*expr, dummy, schema));
        }

        if (values.size() != schema.GetColumnCount()) {
            throw ExecutionException(
                "Column count mismatch: expected " +
                std::to_string(schema.GetColumnCount()) + ", got " +
                std::to_string(values.size()));
        }

        Record record(std::move(values));

        // Find a page with space, starting from the first page
        page_id_t page_id = table->first_page_id;
        bool inserted_ok = false;

        while (page_id != INVALID_PAGE_ID) {
            Page* page = ctx_.bpm->FetchPage(page_id);
            if (!page) throw ExecutionException("Failed to fetch page");

            TablePage tp(page);
            RecordID rid;
            if (tp.InsertRecord(record, schema, &rid)) {
                ctx_.bpm->UnpinPage(page_id, true);
                inserted_ok = true;
                break;
            }

            // Page full — try the next page
            page_id_t next = tp.GetNextPageId();
            ctx_.bpm->UnpinPage(page_id, false);

            if (next == INVALID_PAGE_ID) {
                // Allocate a new page and link it
                page_id_t new_page_id;
                Page* new_page = ctx_.bpm->NewPage(&new_page_id);
                if (!new_page) throw ExecutionException("Failed to allocate page");
                new_page->Init(new_page_id);

                // Link the old last page to the new page
                Page* old_page = ctx_.bpm->FetchPage(page_id);
                if (old_page) {
                    old_page->SetNextPageId(new_page_id);
                    ctx_.bpm->UnpinPage(page_id, true);
                }

                // Insert into the new page
                TablePage new_tp(new_page);
                RecordID new_rid;
                if (new_tp.InsertRecord(record, schema, &new_rid)) {
                    ctx_.bpm->UnpinPage(new_page_id, true);
                    inserted_ok = true;
                    break;
                }
                ctx_.bpm->UnpinPage(new_page_id, true);
            }

            page_id = next;
        }

        if (!inserted_ok) {
            throw ExecutionException("Failed to insert record: no space available");
        }
        inserted++;
    }

    ExecutionResult result;
    result.is_query = false;
    result.message = std::to_string(inserted) + " row(s) inserted.";
    return result;
}

// ============================================================================
// UPDATE — Modify matching records
// ============================================================================

ExecutionResult Executor::ExecuteUpdate(const UpdateNode* node) {
    TableInfo* table = ctx_.catalog->GetTable(node->GetTableName());
    if (!table) throw ExecutionException("Table not found");

    const Schema& schema = table->schema;
    int64_t updated = 0;
    page_id_t page_id = table->first_page_id;

    while (page_id != INVALID_PAGE_ID) {
        Page* page = ctx_.bpm->FetchPage(page_id);
        if (!page) break;

        TablePage tp(page);
        uint16_t num_slots = tp.GetNumRecords();
        bool page_dirty = false;

        for (slot_id_t slot = 0; slot < num_slots; ++slot) {
            if (tp.IsSlotEmpty(slot)) continue;

            Record record = tp.GetRecord(slot, schema);

            // Check WHERE predicate
            if (node->GetPredicate()) {
                Value pred = ExpressionEvaluator::Evaluate(
                    *node->GetPredicate(), record, schema);
                if (!ExpressionEvaluator::ValueToBool(pred)) continue;
            }

            // Apply SET assignments
            std::vector<Value> new_values = record.GetValues();
            for (const auto& assign : node->GetAssignments()) {
                int idx = schema.GetColumnIndex(assign.column_name);
                if (idx < 0) {
                    throw ExecutionException("Column not found: " + assign.column_name);
                }
                new_values[static_cast<size_t>(idx)] =
                    ExpressionEvaluator::Evaluate(*assign.value, record, schema);
            }

            Record new_record(std::move(new_values));
            if (tp.UpdateRecord(slot, new_record, schema)) {
                page_dirty = true;
                updated++;
            }
        }

        page_id_t next = tp.GetNextPageId();
        ctx_.bpm->UnpinPage(page_id, page_dirty);
        page_id = next;
    }

    ExecutionResult result;
    result.is_query = false;
    result.message = std::to_string(updated) + " row(s) updated.";
    return result;
}

// ============================================================================
// DELETE — Remove matching records
// ============================================================================

ExecutionResult Executor::ExecuteDelete(const DeleteNode* node) {
    TableInfo* table = ctx_.catalog->GetTable(node->GetTableName());
    if (!table) throw ExecutionException("Table not found");

    const Schema& schema = table->schema;
    int64_t deleted = 0;
    page_id_t page_id = table->first_page_id;

    while (page_id != INVALID_PAGE_ID) {
        Page* page = ctx_.bpm->FetchPage(page_id);
        if (!page) break;

        TablePage tp(page);
        uint16_t num_slots = tp.GetNumRecords();
        bool page_dirty = false;

        for (slot_id_t slot = 0; slot < num_slots; ++slot) {
            if (tp.IsSlotEmpty(slot)) continue;

            Record record = tp.GetRecord(slot, schema);

            if (node->GetPredicate()) {
                Value pred = ExpressionEvaluator::Evaluate(
                    *node->GetPredicate(), record, schema);
                if (!ExpressionEvaluator::ValueToBool(pred)) continue;
            }

            tp.DeleteRecord(slot);
            page_dirty = true;
            deleted++;
        }

        page_id_t next = tp.GetNextPageId();
        ctx_.bpm->UnpinPage(page_id, page_dirty);
        page_id = next;
    }

    ExecutionResult result;
    result.is_query = false;
    result.message = std::to_string(deleted) + " row(s) deleted.";
    return result;
}

// ============================================================================
// DDL — CREATE TABLE, DROP TABLE, CREATE INDEX
// ============================================================================

ExecutionResult Executor::ExecuteCreateTable(const CreateTableNode* node) {
    std::vector<Column> columns;
    for (const auto& def : node->GetColumns()) {
        columns.emplace_back(def.name, def.data_type, def.max_length);
    }
    Schema schema(std::move(columns));
    ctx_.catalog->CreateTable(node->GetTableName(), schema);

    ExecutionResult result;
    result.is_query = false;
    result.message = "Table '" + node->GetTableName() + "' created.";
    return result;
}

ExecutionResult Executor::ExecuteDropTable(const DropTableNode* node) {
    ctx_.catalog->DropTable(node->GetTableName());

    ExecutionResult result;
    result.is_query = false;
    result.message = "Table '" + node->GetTableName() + "' dropped.";
    return result;
}

ExecutionResult Executor::ExecuteCreateIndex(const CreateIndexNode* node) {
    ctx_.catalog->CreateIndex(
        node->GetIndexName(), node->GetTableName(), node->GetColumnName());

    ExecutionResult result;
    result.is_query = false;
    result.message = "Index '" + node->GetIndexName() + "' created on " +
                     node->GetTableName() + "(" + node->GetColumnName() + ").";
    return result;
}

}  // namespace tinydb
