#pragma once

#include <stdexcept>
#include <string>

namespace tinydb {

// ============================================================================
// Exception Hierarchy
// ============================================================================
// Design decision: We use a single inheritance chain rooted at std::runtime_error.
// This lets callers catch TinyDBException for any TinyDB error, or catch a
// specific subclass (e.g., ParserException) for targeted handling.
//
// Alternative considered: Error codes with std::expected (C++23). Rejected because
// C++17 doesn't have std::expected, and exceptions provide cleaner control flow
// for error cases that abort the current operation (which is most database errors).

/// Base exception for all TinyDB errors.
class TinyDBException : public std::runtime_error {
public:
    explicit TinyDBException(const std::string& msg)
        : std::runtime_error("TinyDB Error: " + msg) {}
};

/// Thrown when the SQL lexer encounters invalid input.
/// Examples: unterminated string literal, unrecognized character.
class LexerException : public TinyDBException {
public:
    LexerException(const std::string& msg, size_t line, size_t column)
        : TinyDBException("Lexer error at line " + std::to_string(line) +
                          ", column " + std::to_string(column) + ": " + msg),
          line_(line), column_(column) {}

    size_t GetLine() const { return line_; }
    size_t GetColumn() const { return column_; }

private:
    size_t line_;
    size_t column_;
};

/// Thrown when the SQL parser encounters a syntax error.
/// Examples: unexpected token, missing closing parenthesis.
class ParserException : public TinyDBException {
public:
    ParserException(const std::string& msg, size_t line, size_t column)
        : TinyDBException("Parse error at line " + std::to_string(line) +
                          ", column " + std::to_string(column) + ": " + msg),
          line_(line), column_(column) {}

    size_t GetLine() const { return line_; }
    size_t GetColumn() const { return column_; }

private:
    size_t line_;
    size_t column_;
};

/// Thrown when storage operations fail.
/// Examples: page allocation failure, disk I/O error, corrupt page.
class StorageException : public TinyDBException {
public:
    explicit StorageException(const std::string& msg)
        : TinyDBException("Storage error: " + msg) {}
};

/// Thrown when the buffer pool cannot serve a request.
/// Examples: all pages pinned (no eviction candidate), invalid page ID.
class BufferException : public TinyDBException {
public:
    explicit BufferException(const std::string& msg)
        : TinyDBException("Buffer pool error: " + msg) {}
};

/// Thrown when query execution fails.
/// Examples: type mismatch in comparison, table not found, column not found.
class ExecutionException : public TinyDBException {
public:
    explicit ExecutionException(const std::string& msg)
        : TinyDBException("Execution error: " + msg) {}
};

/// Thrown when transaction operations fail.
/// Examples: deadlock detected, WAL write failure.
class TransactionException : public TinyDBException {
public:
    explicit TransactionException(const std::string& msg)
        : TinyDBException("Transaction error: " + msg) {}
};

/// Thrown when catalog operations fail.
/// Examples: table already exists, table not found, duplicate column name.
class CatalogException : public TinyDBException {
public:
    explicit CatalogException(const std::string& msg)
        : TinyDBException("Catalog error: " + msg) {}
};

/// Thrown when index operations fail.
/// Examples: duplicate key in unique index, index corruption.
class IndexException : public TinyDBException {
public:
    explicit IndexException(const std::string& msg)
        : TinyDBException("Index error: " + msg) {}
};

}  // namespace tinydb
