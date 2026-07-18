#pragma once

#include "tinydb/utils/types.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tinydb {

// ============================================================================
// Expression Nodes — represent values and computations in SQL
// ============================================================================
// Design decision: We use a class hierarchy with virtual destructors instead
// of std::variant<> for expression nodes. While variant avoids heap allocation,
// the recursive nature of expressions (BinaryExpression contains two
// sub-expressions) makes variant impractical — you'd need forward declaration
// hacks and recursive variant, which is complex and unreadable.
//
// unique_ptr ownership ensures no memory leaks without manual delete calls.

/// Base class for all expression nodes in the AST.
struct Expression {
    virtual ~Expression() = default;
};

/// A literal value: 42, 3.14, 'hello', true, NULL
struct LiteralExpression : Expression {
    Value value;

    explicit LiteralExpression(Value val) : value(std::move(val)) {}
};

/// A column reference: column_name or table_name.column_name
struct ColumnExpression : Expression {
    std::string table_name;   // Empty if unqualified
    std::string column_name;

    explicit ColumnExpression(std::string col)
        : column_name(std::move(col)) {}

    ColumnExpression(std::string table, std::string col)
        : table_name(std::move(table)), column_name(std::move(col)) {}
};

/// A binary operation: left op right (e.g., age > 18, x AND y)
struct BinaryExpression : Expression {
    std::unique_ptr<Expression> left;
    std::string op;  // "=", "!=", "<", ">", "<=", ">=", "AND", "OR", "+", "-", "/"
    std::unique_ptr<Expression> right;

    BinaryExpression(std::unique_ptr<Expression> l, std::string o,
                     std::unique_ptr<Expression> r)
        : left(std::move(l)), op(std::move(o)), right(std::move(r)) {}
};

/// A unary operation: NOT expr, -expr
struct UnaryExpression : Expression {
    std::string op;  // "NOT", "-"
    std::unique_ptr<Expression> operand;

    UnaryExpression(std::string o, std::unique_ptr<Expression> operand)
        : op(std::move(o)), operand(std::move(operand)) {}
};

/// An aggregate function call: COUNT(*), MIN(col), MAX(col), AVG(col), SUM(col)
struct AggregateExpression : Expression {
    AggFunc func;
    std::unique_ptr<Expression> arg;  // nullptr for COUNT(*)
    bool is_star;                     // true for COUNT(*)

    AggregateExpression(AggFunc f, std::unique_ptr<Expression> a, bool star = false)
        : func(f), arg(std::move(a)), is_star(star) {}
};

// ============================================================================
// Supporting Structures
// ============================================================================

/// A column definition in CREATE TABLE: name TYPE(max_length)
struct ColumnDef {
    std::string name;
    DataType data_type;
    uint32_t max_length;  // For VARCHAR; 0 for fixed-size types

    ColumnDef(std::string n, DataType t, uint32_t max_len = 0)
        : name(std::move(n)), data_type(t), max_length(max_len) {}
};

/// An assignment in UPDATE ... SET: column = expression
struct Assignment {
    std::string column_name;
    std::unique_ptr<Expression> value;

    Assignment(std::string col, std::unique_ptr<Expression> val)
        : column_name(std::move(col)), value(std::move(val)) {}
};

/// An ORDER BY clause element: column ASC/DESC
struct OrderByClause {
    std::string column_name;
    bool ascending;

    OrderByClause(std::string col, bool asc = true)
        : column_name(std::move(col)), ascending(asc) {}
};

// ============================================================================
// Statement Nodes — represent complete SQL statements
// ============================================================================

/// Base class for all statement nodes in the AST.
struct Statement {
    virtual ~Statement() = default;
};

/// CREATE TABLE table_name (col1 TYPE, col2 TYPE, ...)
struct CreateTableStatement : Statement {
    std::string table_name;
    std::vector<ColumnDef> columns;

    CreateTableStatement(std::string name, std::vector<ColumnDef> cols)
        : table_name(std::move(name)), columns(std::move(cols)) {}
};

/// DROP TABLE table_name
struct DropTableStatement : Statement {
    std::string table_name;

    explicit DropTableStatement(std::string name)
        : table_name(std::move(name)) {}
};

/// INSERT INTO table_name VALUES (val1, val2, ...), (val3, val4, ...), ...
struct InsertStatement : Statement {
    std::string table_name;
    std::vector<std::vector<std::unique_ptr<Expression>>> values;

    InsertStatement(std::string name,
                    std::vector<std::vector<std::unique_ptr<Expression>>> vals)
        : table_name(std::move(name)), values(std::move(vals)) {}
};

/// DELETE FROM table_name [WHERE condition]
struct DeleteStatement : Statement {
    std::string table_name;
    std::unique_ptr<Expression> where_clause;  // nullptr if no WHERE

    DeleteStatement(std::string name, std::unique_ptr<Expression> where)
        : table_name(std::move(name)), where_clause(std::move(where)) {}
};

/// UPDATE table_name SET col1 = val1, col2 = val2 [WHERE condition]
struct UpdateStatement : Statement {
    std::string table_name;
    std::vector<Assignment> assignments;
    std::unique_ptr<Expression> where_clause;  // nullptr if no WHERE

    UpdateStatement(std::string name, std::vector<Assignment> assigns,
                    std::unique_ptr<Expression> where)
        : table_name(std::move(name)), assignments(std::move(assigns)),
          where_clause(std::move(where)) {}
};

/// SELECT [columns | *] FROM table_name [WHERE cond] [ORDER BY col] [LIMIT n]
struct SelectStatement : Statement {
    std::vector<std::unique_ptr<Expression>> columns;
    bool select_all;  // true for SELECT *
    std::string from_table;
    std::unique_ptr<Expression> where_clause;
    std::vector<OrderByClause> order_by;
    std::optional<int64_t> limit;

    SelectStatement()
        : select_all(false) {}
};

/// CREATE INDEX index_name ON table_name (column_name)
struct CreateIndexStatement : Statement {
    std::string index_name;
    std::string table_name;
    std::string column_name;

    CreateIndexStatement(std::string idx, std::string table, std::string col)
        : index_name(std::move(idx)), table_name(std::move(table)),
          column_name(std::move(col)) {}
};

/// BEGIN — starts a transaction
struct BeginStatement : Statement {};

/// COMMIT — commits the current transaction
struct CommitStatement : Statement {};

/// ROLLBACK — aborts the current transaction
struct RollbackStatement : Statement {};

}  // namespace tinydb
