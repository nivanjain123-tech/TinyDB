#pragma once

#include "tinydb/parser/ast.h"
#include "tinydb/storage/record.h"
#include "tinydb/utils/types.h"

#include <memory>
#include <string>
#include <vector>

namespace tinydb {

// ============================================================================
// PlanNodeType — identifies each logical operator in the query plan
// ============================================================================

enum class PlanNodeType : uint8_t {
    SEQ_SCAN, INDEX_SCAN, FILTER, PROJECTION, ORDER_BY, LIMIT,
    AGGREGATE, INSERT, UPDATE, DELETE_OP, CREATE_TABLE, DROP_TABLE,
    CREATE_INDEX
};

// ============================================================================
// PlanNode — Base class for all logical plan nodes
// ============================================================================

class PlanNode {
public:
    virtual ~PlanNode() = default;
    virtual PlanNodeType GetType() const = 0;

    void AddChild(std::unique_ptr<PlanNode> child) {
        children_.push_back(std::move(child));
    }

    const std::vector<std::unique_ptr<PlanNode>>& GetChildren() const {
        return children_;
    }

protected:
    std::vector<std::unique_ptr<PlanNode>> children_;
};

// ============================================================================
// Scan Nodes — Data Sources
// ============================================================================

class SeqScanNode : public PlanNode {
public:
    SeqScanNode(std::string table_name, const Schema* schema,
                std::unique_ptr<Expression> predicate = nullptr)
        : table_name_(std::move(table_name)), schema_(schema),
          predicate_(std::move(predicate)) {}

    PlanNodeType GetType() const override { return PlanNodeType::SEQ_SCAN; }
    const std::string& GetTableName() const { return table_name_; }
    const Schema* GetSchema() const { return schema_; }
    const Expression* GetPredicate() const { return predicate_.get(); }

    /// Transfers predicate ownership out (used by optimizer)
    std::unique_ptr<Expression> TakePredicate() { return std::move(predicate_); }

    /// Sets a new predicate (used by optimizer for predicate pushdown)
    void SetPredicate(std::unique_ptr<Expression> pred) {
        predicate_ = std::move(pred);
    }

private:
    std::string table_name_;
    const Schema* schema_;
    std::unique_ptr<Expression> predicate_;
};

class IndexScanNode : public PlanNode {
public:
    IndexScanNode(std::string table_name, std::string index_name,
                  const Schema* schema, std::unique_ptr<Expression> key)
        : table_name_(std::move(table_name)), index_name_(std::move(index_name)),
          schema_(schema), key_value_(std::move(key)) {}

    PlanNodeType GetType() const override { return PlanNodeType::INDEX_SCAN; }
    const std::string& GetTableName() const { return table_name_; }
    const std::string& GetIndexName() const { return index_name_; }
    const Schema* GetSchema() const { return schema_; }
    const Expression* GetKeyValue() const { return key_value_.get(); }

private:
    std::string table_name_;
    std::string index_name_;
    const Schema* schema_;
    std::unique_ptr<Expression> key_value_;
};

// ============================================================================
// Relational Operator Nodes
// ============================================================================

class FilterNode : public PlanNode {
public:
    explicit FilterNode(std::unique_ptr<Expression> predicate)
        : predicate_(std::move(predicate)) {}

    PlanNodeType GetType() const override { return PlanNodeType::FILTER; }
    const Expression* GetPredicate() const { return predicate_.get(); }
    std::unique_ptr<Expression> TakePredicate() { return std::move(predicate_); }

private:
    std::unique_ptr<Expression> predicate_;
};

class ProjectionNode : public PlanNode {
public:
    explicit ProjectionNode(std::vector<std::unique_ptr<Expression>> columns)
        : columns_(std::move(columns)) {}

    PlanNodeType GetType() const override { return PlanNodeType::PROJECTION; }
    const std::vector<std::unique_ptr<Expression>>& GetColumns() const { return columns_; }

private:
    std::vector<std::unique_ptr<Expression>> columns_;
};

class OrderByNode : public PlanNode {
public:
    explicit OrderByNode(std::vector<OrderByClause> sort_keys)
        : sort_keys_(std::move(sort_keys)) {}

    PlanNodeType GetType() const override { return PlanNodeType::ORDER_BY; }
    const std::vector<OrderByClause>& GetSortKeys() const { return sort_keys_; }

private:
    std::vector<OrderByClause> sort_keys_;
};

class LimitNode : public PlanNode {
public:
    explicit LimitNode(int64_t count) : count_(count) {}

    PlanNodeType GetType() const override { return PlanNodeType::LIMIT; }
    int64_t GetCount() const { return count_; }

private:
    int64_t count_;
};

class AggregateNode : public PlanNode {
public:
    explicit AggregateNode(std::vector<std::unique_ptr<Expression>> aggregates)
        : aggregates_(std::move(aggregates)) {}

    PlanNodeType GetType() const override { return PlanNodeType::AGGREGATE; }
    const std::vector<std::unique_ptr<Expression>>& GetAggregates() const {
        return aggregates_;
    }

private:
    std::vector<std::unique_ptr<Expression>> aggregates_;
};

// ============================================================================
// DML Nodes — Data Modification
// ============================================================================

class InsertNode : public PlanNode {
public:
    InsertNode(std::string table_name, const Schema* schema,
               std::vector<std::vector<std::unique_ptr<Expression>>> values)
        : table_name_(std::move(table_name)), schema_(schema),
          values_(std::move(values)) {}

    PlanNodeType GetType() const override { return PlanNodeType::INSERT; }
    const std::string& GetTableName() const { return table_name_; }
    const Schema* GetSchema() const { return schema_; }
    const std::vector<std::vector<std::unique_ptr<Expression>>>& GetValues() const {
        return values_;
    }

private:
    std::string table_name_;
    const Schema* schema_;
    std::vector<std::vector<std::unique_ptr<Expression>>> values_;
};

class UpdateNode : public PlanNode {
public:
    UpdateNode(std::string table_name, const Schema* schema,
               std::vector<Assignment> assignments,
               std::unique_ptr<Expression> predicate)
        : table_name_(std::move(table_name)), schema_(schema),
          assignments_(std::move(assignments)), predicate_(std::move(predicate)) {}

    PlanNodeType GetType() const override { return PlanNodeType::UPDATE; }
    const std::string& GetTableName() const { return table_name_; }
    const Schema* GetSchema() const { return schema_; }
    const std::vector<Assignment>& GetAssignments() const { return assignments_; }
    const Expression* GetPredicate() const { return predicate_.get(); }

private:
    std::string table_name_;
    const Schema* schema_;
    std::vector<Assignment> assignments_;
    std::unique_ptr<Expression> predicate_;
};

class DeleteNode : public PlanNode {
public:
    DeleteNode(std::string table_name, const Schema* schema,
               std::unique_ptr<Expression> predicate)
        : table_name_(std::move(table_name)), schema_(schema),
          predicate_(std::move(predicate)) {}

    PlanNodeType GetType() const override { return PlanNodeType::DELETE_OP; }
    const std::string& GetTableName() const { return table_name_; }
    const Schema* GetSchema() const { return schema_; }
    const Expression* GetPredicate() const { return predicate_.get(); }

private:
    std::string table_name_;
    const Schema* schema_;
    std::unique_ptr<Expression> predicate_;
};

// ============================================================================
// DDL Nodes — Schema Modification
// ============================================================================

class CreateTableNode : public PlanNode {
public:
    CreateTableNode(std::string table_name, std::vector<ColumnDef> columns)
        : table_name_(std::move(table_name)), columns_(std::move(columns)) {}

    PlanNodeType GetType() const override { return PlanNodeType::CREATE_TABLE; }
    const std::string& GetTableName() const { return table_name_; }
    const std::vector<ColumnDef>& GetColumns() const { return columns_; }

private:
    std::string table_name_;
    std::vector<ColumnDef> columns_;
};

class DropTableNode : public PlanNode {
public:
    explicit DropTableNode(std::string table_name)
        : table_name_(std::move(table_name)) {}

    PlanNodeType GetType() const override { return PlanNodeType::DROP_TABLE; }
    const std::string& GetTableName() const { return table_name_; }

private:
    std::string table_name_;
};

class CreateIndexNode : public PlanNode {
public:
    CreateIndexNode(std::string index_name, std::string table_name,
                    std::string column_name)
        : index_name_(std::move(index_name)), table_name_(std::move(table_name)),
          column_name_(std::move(column_name)) {}

    PlanNodeType GetType() const override { return PlanNodeType::CREATE_INDEX; }
    const std::string& GetIndexName() const { return index_name_; }
    const std::string& GetTableName() const { return table_name_; }
    const std::string& GetColumnName() const { return column_name_; }

private:
    std::string index_name_;
    std::string table_name_;
    std::string column_name_;
};

}  // namespace tinydb
