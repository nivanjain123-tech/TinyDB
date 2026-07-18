#include "tinydb/executor/expression_evaluator.h"
#include "tinydb/utils/error.h"

namespace tinydb {

// ============================================================================
// Evaluate — Main Dispatch
// ============================================================================

Value ExpressionEvaluator::Evaluate(const Expression& expr, const Record& row,
                                     const Schema& schema) {
    if (auto* e = dynamic_cast<const LiteralExpression*>(&expr)) {
        return EvaluateLiteral(*e);
    }
    if (auto* e = dynamic_cast<const ColumnExpression*>(&expr)) {
        return EvaluateColumn(*e, row, schema);
    }
    if (auto* e = dynamic_cast<const BinaryExpression*>(&expr)) {
        return EvaluateBinary(*e, row, schema);
    }
    if (auto* e = dynamic_cast<const UnaryExpression*>(&expr)) {
        return EvaluateUnary(*e, row, schema);
    }
    throw ExecutionException("Unknown expression type");
}

// ============================================================================
// Literal — Returns the value directly
// ============================================================================

Value ExpressionEvaluator::EvaluateLiteral(const LiteralExpression& expr) {
    return expr.value;
}

// ============================================================================
// Column Reference — Looks up the value in the record
// ============================================================================

Value ExpressionEvaluator::EvaluateColumn(const ColumnExpression& expr,
                                           const Record& row,
                                           const Schema& schema) {
    int idx = schema.GetColumnIndex(expr.column_name);
    if (idx < 0) {
        throw ExecutionException("Column '" + expr.column_name + "' not found");
    }
    return row.GetValue(static_cast<size_t>(idx));
}

// ============================================================================
// Binary Expression — Comparison, Logic, Arithmetic
// ============================================================================

Value ExpressionEvaluator::EvaluateBinary(const BinaryExpression& expr,
                                           const Record& row,
                                           const Schema& schema) {
    Value left = Evaluate(*expr.left, row, schema);
    Value right = Evaluate(*expr.right, row, schema);

    // Logical operators
    if (expr.op == "AND") {
        return Value{ValueToBool(left) && ValueToBool(right)};
    }
    if (expr.op == "OR") {
        return Value{ValueToBool(left) || ValueToBool(right)};
    }

    // NULL comparisons: anything compared to NULL is false (SQL semantics)
    if (IsNull(left) || IsNull(right)) {
        return Value{false};
    }

    // Comparison operators
    if (expr.op == "=" || expr.op == "!=" || expr.op == "<" ||
        expr.op == ">" || expr.op == "<=" || expr.op == ">=") {
        int cmp = CompareValues(left, right);
        bool result = false;
        if (expr.op == "=")       result = (cmp == 0);
        else if (expr.op == "!=") result = (cmp != 0);
        else if (expr.op == "<")  result = (cmp < 0);
        else if (expr.op == ">")  result = (cmp > 0);
        else if (expr.op == "<=") result = (cmp <= 0);
        else if (expr.op == ">=") result = (cmp >= 0);
        return Value{result};
    }

    // Arithmetic operators
    if (expr.op == "+" || expr.op == "-" || expr.op == "/" || expr.op == "*") {
        // Promote to double if either side is double
        if (std::holds_alternative<double>(left) ||
            std::holds_alternative<double>(right)) {
            double l = std::holds_alternative<double>(left)
                ? std::get<double>(left)
                : static_cast<double>(std::get<int64_t>(left));
            double r = std::holds_alternative<double>(right)
                ? std::get<double>(right)
                : static_cast<double>(std::get<int64_t>(right));

            if (expr.op == "+") return Value{l + r};
            if (expr.op == "-") return Value{l - r};
            if (expr.op == "*") return Value{l * r};
            if (expr.op == "/") {
                if (r == 0.0) throw ExecutionException("Division by zero");
                return Value{l / r};
            }
        } else if (std::holds_alternative<int64_t>(left) &&
                   std::holds_alternative<int64_t>(right)) {
            int64_t l = std::get<int64_t>(left);
            int64_t r = std::get<int64_t>(right);

            if (expr.op == "+") return Value{l + r};
            if (expr.op == "-") return Value{l - r};
            if (expr.op == "*") return Value{l * r};
            if (expr.op == "/") {
                if (r == 0) throw ExecutionException("Division by zero");
                return Value{l / r};
            }
        }
    }

    throw ExecutionException("Unsupported operator: " + expr.op);
}

// ============================================================================
// Unary Expression — NOT, negation
// ============================================================================

Value ExpressionEvaluator::EvaluateUnary(const UnaryExpression& expr,
                                          const Record& row,
                                          const Schema& schema) {
    Value val = Evaluate(*expr.operand, row, schema);

    if (expr.op == "NOT") {
        return Value{!ValueToBool(val)};
    }
    if (expr.op == "-") {
        if (std::holds_alternative<int64_t>(val)) {
            return Value{-std::get<int64_t>(val)};
        }
        if (std::holds_alternative<double>(val)) {
            return Value{-std::get<double>(val)};
        }
        throw ExecutionException("Cannot negate non-numeric value");
    }

    throw ExecutionException("Unknown unary operator: " + expr.op);
}

// ============================================================================
// CompareValues — Type-aware comparison with promotion
// ============================================================================

int ExpressionEvaluator::CompareValues(const Value& left, const Value& right) {
    // Same-type comparisons
    if (std::holds_alternative<int64_t>(left) &&
        std::holds_alternative<int64_t>(right)) {
        int64_t l = std::get<int64_t>(left);
        int64_t r = std::get<int64_t>(right);
        return (l < r) ? -1 : (l > r) ? 1 : 0;
    }
    if (std::holds_alternative<double>(left) &&
        std::holds_alternative<double>(right)) {
        double l = std::get<double>(left);
        double r = std::get<double>(right);
        return (l < r) ? -1 : (l > r) ? 1 : 0;
    }
    if (std::holds_alternative<std::string>(left) &&
        std::holds_alternative<std::string>(right)) {
        return std::get<std::string>(left).compare(std::get<std::string>(right));
    }
    if (std::holds_alternative<bool>(left) &&
        std::holds_alternative<bool>(right)) {
        bool l = std::get<bool>(left);
        bool r = std::get<bool>(right);
        return (l == r) ? 0 : (l < r) ? -1 : 1;
    }

    // Cross-type: int vs double — promote int to double
    if (std::holds_alternative<int64_t>(left) &&
        std::holds_alternative<double>(right)) {
        double l = static_cast<double>(std::get<int64_t>(left));
        double r = std::get<double>(right);
        return (l < r) ? -1 : (l > r) ? 1 : 0;
    }
    if (std::holds_alternative<double>(left) &&
        std::holds_alternative<int64_t>(right)) {
        double l = std::get<double>(left);
        double r = static_cast<double>(std::get<int64_t>(right));
        return (l < r) ? -1 : (l > r) ? 1 : 0;
    }

    throw ExecutionException("Cannot compare values of incompatible types");
}

// ============================================================================
// ValueToBool — For WHERE clause evaluation
// ============================================================================

bool ExpressionEvaluator::ValueToBool(const Value& val) {
    if (IsNull(val)) return false;
    if (std::holds_alternative<bool>(val)) return std::get<bool>(val);
    if (std::holds_alternative<int64_t>(val)) return std::get<int64_t>(val) != 0;
    if (std::holds_alternative<double>(val)) return std::get<double>(val) != 0.0;
    if (std::holds_alternative<std::string>(val))
        return !std::get<std::string>(val).empty();
    return false;
}

}  // namespace tinydb
