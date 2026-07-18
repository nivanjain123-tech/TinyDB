#pragma once

#include <string>
#include <cstddef>

namespace tinydb {

// ============================================================================
// TokenType — Every distinct lexical element in TinyDB SQL
// ============================================================================
// The lexer transforms a raw SQL string into a stream of these typed tokens.
// Each enum value maps to exactly one syntactic role, making the parser's
// job a series of simple token-type checks.

enum class TokenType : uint8_t {
    // ── SQL Keywords ─────────────────────────────────────────────────────
    SELECT, FROM, WHERE, INSERT, INTO, VALUES,
    UPDATE, SET, DELETE, CREATE, DROP, TABLE,
    INDEX, ON, ORDER, BY, ASC, DESC, LIMIT,
    AND, OR, NOT,
    BEGIN_TXN, COMMIT, ROLLBACK,
    PRIMARY, KEY,

    // ── Aggregate Functions ──────────────────────────────────────────────
    COUNT, MIN, MAX, AVG, SUM,

    // ── Type Keywords ────────────────────────────────────────────────────
    INT_TYPE, DOUBLE_TYPE, BOOLEAN_TYPE, TEXT_TYPE, VARCHAR_TYPE,

    // ── Boolean / Null Literals ──────────────────────────────────────────
    TRUE_LITERAL, FALSE_LITERAL, NULL_LITERAL,

    // ── Symbols ──────────────────────────────────────────────────────────
    LPAREN, RPAREN, COMMA, SEMICOLON, STAR, DOT,

    // ── Comparison Operators ─────────────────────────────────────────────
    EQ,     // =
    NEQ,    // != or <>
    LT,     // <
    GT,     // >
    LTE,    // <=
    GTE,    // >=

    // ── Arithmetic Operators ─────────────────────────────────────────────
    PLUS, MINUS, SLASH,

    // ── Literals ─────────────────────────────────────────────────────────
    INTEGER_LITERAL,
    DOUBLE_LITERAL,
    STRING_LITERAL,
    IDENTIFIER,

    // ── Special ──────────────────────────────────────────────────────────
    END_OF_FILE,
    UNKNOWN
};

/// Converts a TokenType to its string name (for debugging and error messages).
inline std::string TokenTypeToString(TokenType type) {
    switch (type) {
        case TokenType::SELECT:          return "SELECT";
        case TokenType::FROM:            return "FROM";
        case TokenType::WHERE:           return "WHERE";
        case TokenType::INSERT:          return "INSERT";
        case TokenType::INTO:            return "INTO";
        case TokenType::VALUES:          return "VALUES";
        case TokenType::UPDATE:          return "UPDATE";
        case TokenType::SET:             return "SET";
        case TokenType::DELETE:          return "DELETE";
        case TokenType::CREATE:          return "CREATE";
        case TokenType::DROP:            return "DROP";
        case TokenType::TABLE:           return "TABLE";
        case TokenType::INDEX:           return "INDEX";
        case TokenType::ON:              return "ON";
        case TokenType::ORDER:           return "ORDER";
        case TokenType::BY:             return "BY";
        case TokenType::ASC:             return "ASC";
        case TokenType::DESC:            return "DESC";
        case TokenType::LIMIT:           return "LIMIT";
        case TokenType::AND:             return "AND";
        case TokenType::OR:              return "OR";
        case TokenType::NOT:             return "NOT";
        case TokenType::BEGIN_TXN:       return "BEGIN";
        case TokenType::COMMIT:          return "COMMIT";
        case TokenType::ROLLBACK:        return "ROLLBACK";
        case TokenType::PRIMARY:         return "PRIMARY";
        case TokenType::KEY:             return "KEY";
        case TokenType::COUNT:           return "COUNT";
        case TokenType::MIN:             return "MIN";
        case TokenType::MAX:             return "MAX";
        case TokenType::AVG:             return "AVG";
        case TokenType::SUM:             return "SUM";
        case TokenType::INT_TYPE:        return "INT";
        case TokenType::DOUBLE_TYPE:     return "DOUBLE";
        case TokenType::BOOLEAN_TYPE:    return "BOOLEAN";
        case TokenType::TEXT_TYPE:       return "TEXT";
        case TokenType::VARCHAR_TYPE:    return "VARCHAR";
        case TokenType::TRUE_LITERAL:    return "TRUE";
        case TokenType::FALSE_LITERAL:   return "FALSE";
        case TokenType::NULL_LITERAL:    return "NULL";
        case TokenType::LPAREN:          return "(";
        case TokenType::RPAREN:          return ")";
        case TokenType::COMMA:           return ",";
        case TokenType::SEMICOLON:       return ";";
        case TokenType::STAR:            return "*";
        case TokenType::DOT:            return ".";
        case TokenType::EQ:              return "=";
        case TokenType::NEQ:             return "!=";
        case TokenType::LT:              return "<";
        case TokenType::GT:              return ">";
        case TokenType::LTE:             return "<=";
        case TokenType::GTE:             return ">=";
        case TokenType::PLUS:            return "+";
        case TokenType::MINUS:           return "-";
        case TokenType::SLASH:           return "/";
        case TokenType::INTEGER_LITERAL: return "INTEGER_LITERAL";
        case TokenType::DOUBLE_LITERAL:  return "DOUBLE_LITERAL";
        case TokenType::STRING_LITERAL:  return "STRING_LITERAL";
        case TokenType::IDENTIFIER:      return "IDENTIFIER";
        case TokenType::END_OF_FILE:     return "EOF";
        case TokenType::UNKNOWN:         return "UNKNOWN";
    }
    return "UNKNOWN";
}

// ============================================================================
// Token — a single lexical unit with source location
// ============================================================================
// Storing line and column enables precise error messages like:
//   "Parse error at line 3, column 15: expected ')'"
// This is critical for a usable SQL shell.

struct Token {
    TokenType type;
    std::string value;
    size_t line;
    size_t column;

    Token() : type(TokenType::UNKNOWN), line(0), column(0) {}

    Token(TokenType type, std::string value, size_t line, size_t column)
        : type(type), value(std::move(value)), line(line), column(column) {}
};

}  // namespace tinydb
