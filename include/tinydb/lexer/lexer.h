#pragma once

#include "tinydb/lexer/token.h"

#include <string>
#include <vector>
#include <unordered_map>

namespace tinydb {

// ============================================================================
// Lexer — Hand-Written SQL Tokenizer
// ============================================================================
// Design decision: A hand-written lexer (rather than a regex-based or
// generator-based one) gives us:
//   1. Full control over error messages with precise line/column info
//   2. Zero external dependencies
//   3. Straightforward debugging — every state transition is explicit
//   4. O(n) single-pass performance with no backtracking
//
// The lexer maintains a cursor (pos_) that advances through the source
// string. Each call to NextToken() dispatches based on the current
// character to a specialized reader (ReadNumber, ReadString, etc.).

class Lexer {
public:
    /// Constructs a lexer for the given SQL source string.
    explicit Lexer(const std::string& source);

    /// Returns the next token and advances the cursor.
    /// Returns END_OF_FILE when input is exhausted.
    Token NextToken();

    /// Convenience: tokenizes the entire input into a vector.
    std::vector<Token> Tokenize();

private:
    // ── Character-level helpers ──────────────────────────────────────────
    /// Returns the current character without advancing.
    char Peek() const;

    /// Returns the character after the current one (lookahead by 1).
    char PeekNext() const;

    /// Returns the current character and advances the cursor.
    char Advance();

    /// Returns true if the cursor has reached the end of input.
    bool IsAtEnd() const;

    /// Skips whitespace and single-line comments (-- ...).
    void SkipWhitespaceAndComments();

    // ── Token readers ────────────────────────────────────────────────────
    // Each reader assumes the cursor is positioned at the first character
    // of the token and advances past the last character.

    /// Reads an identifier or SQL keyword. Called when current char is
    /// [a-zA-Z_]. Keywords are matched case-insensitively via keyword_map_.
    Token ReadIdentifierOrKeyword();

    /// Reads a numeric literal (integer or double). Called when current
    /// char is [0-9]. Recognizes decimal points for doubles.
    Token ReadNumber();

    /// Reads a string literal enclosed in single or double quotes.
    /// Supports escape sequences: \\ \' \" \n \t
    Token ReadString();

    /// Reads an operator token (=, !=, <, >, <=, >=, <>, +, -, /, *).
    /// Handles two-character operators via lookahead.
    Token ReadOperator();

    /// Creates a token at the current line/column with the given type.
    Token MakeToken(TokenType type, const std::string& value) const;

    // ── State ────────────────────────────────────────────────────────────
    std::string source_;   // The complete SQL input string
    size_t pos_;           // Current byte position in source_
    size_t line_;          // Current line number (1-based for user display)
    size_t column_;        // Current column number (1-based)

    // ── Keyword map ──────────────────────────────────────────────────────
    // Static map from uppercase keyword strings to their TokenType.
    // Built once, shared across all Lexer instances.
    static const std::unordered_map<std::string, TokenType> keyword_map_;
};

}  // namespace tinydb
