#pragma once

#include "tinydb/parser/ast.h"
#include "tinydb/storage/record.h"
#include "tinydb/utils/types.h"

namespace tinydb {

// ============================================================================
// ExpressionEvaluator — Evaluates AST Expressions Against Records
// ============================================================================
// Used by the executor to evaluate WHERE predicates, projection expressions,
// and SET assignments against individual records.

class ExpressionEvaluator {
public:
    /// Evaluates an expression in the context of a record and its schema.
    static Value Evaluate(const Expression& expr, const Record& row,
                          const Schema& schema);

    /// Compares two Values. Returns -1 (less), 0 (equal), or 1 (greater).
    /// Handles cross-type comparison (int vs double) by promotion.
    static int CompareValues(const Value& left, const Value& right);

    /// Converts a Value to a boolean for predicate evaluation.
    static bool ValueToBool(const Value& val);

private:
    static Value EvaluateLiteral(const LiteralExpression& expr);
    static Value EvaluateColumn(const ColumnExpression& expr, const Record& row,
                                const Schema& schema);
    static Value EvaluateBinary(const BinaryExpression& expr, const Record& row,
                                const Schema& schema);
    static Value EvaluateUnary(const UnaryExpression& expr, const Record& row,
                               const Schema& schema);
};

}  // namespace tinydb
