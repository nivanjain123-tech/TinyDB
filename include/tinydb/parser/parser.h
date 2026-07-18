#pragma once

#include "tinydb/lexer/token.h"
#include "tinydb/parser/ast.h"

#include <memory>
#include <vector>

namespace tinydb {

// ============================================================================
// Parser — Recursive Descent SQL Parser
// ============================================================================
// Transforms a stream of tokens into an Abstract Syntax Tree (AST).
//
// Grammar (simplified EBNF — each rule maps to a method):
//
//   statement      → create_table | drop_table | insert | delete
//                  | update | select | create_index
//                  | begin | commit | rollback
//
//   create_table   → CREATE TABLE identifier '(' column_def_list ')'
//   drop_table     → DROP TABLE identifier
//   insert         → INSERT INTO identifier VALUES '(' expr_list ')' (',' '(' expr_list ')')*
//   delete         → DELETE FROM identifier (WHERE expression)?
//   update         → UPDATE identifier SET assignment_list (WHERE expression)?
//   select         → SELECT select_list FROM identifier
//                    (WHERE expression)? (ORDER BY order_list)? (LIMIT integer)?
//   create_index   → CREATE INDEX identifier ON identifier '(' identifier ')'
//
//   expression     → or_expr
//   or_expr        → and_expr (OR and_expr)*
//   and_expr       → comparison (AND comparison)*
//   comparison     → primary ((= | != | < | > | <= | >=) primary)?
//   primary        → literal | column_ref | aggregate
//                  | '(' expression ')' | NOT primary | '-' primary
//
// Design decision: Recursive descent was chosen because:
//   1. The grammar is simple (no left recursion, bounded lookahead)
//   2. Error messages can pinpoint exact token positions
//   3. No parser generator dependency
//   4. Easy to extend with new statement types

class Parser {
public:
    /// Constructs a parser from a token stream (typically from Lexer::Tokenize).
    explicit Parser(const std::vector<Token>& tokens);

    /// Parses a single SQL statement.
    std::unique_ptr<Statement> Parse();

    /// Parses multiple semicolon-separated statements.
    std::vector<std::unique_ptr<Statement>> ParseAll();

private:
    // ── Statement parsers ────────────────────────────────────────────────
    std::unique_ptr<Statement> ParseStatement();
    std::unique_ptr<Statement> ParseCreateTable();
    std::unique_ptr<Statement> ParseDropTable();
    std::unique_ptr<Statement> ParseCreateIndex();
    std::unique_ptr<Statement> ParseInsert();
    std::unique_ptr<Statement> ParseDelete();
    std::unique_ptr<Statement> ParseUpdate();
    std::unique_ptr<Statement> ParseSelect();

    // ── Expression parsers (ordered by precedence, lowest first) ─────────
    std::unique_ptr<Expression> ParseExpression();
    std::unique_ptr<Expression> ParseOrExpr();
    std::unique_ptr<Expression> ParseAndExpr();
    std::unique_ptr<Expression> ParseComparison();
    std::unique_ptr<Expression> ParseAdditive();
    std::unique_ptr<Expression> ParsePrimary();

    // ── Helper parsers ───────────────────────────────────────────────────
    ColumnDef ParseColumnDef();
    DataType ParseDataType(uint32_t& max_length);
    std::vector<std::unique_ptr<Expression>> ParseExpressionList();
    std::unique_ptr<Expression> ParseAggregate(AggFunc func);

    // ── Token manipulation ───────────────────────────────────────────────
    /// Returns the current token without consuming it.
    const Token& Peek() const;

    /// Returns the current token and advances the cursor.
    Token Advance();

    /// If the current token matches the type, consumes and returns true.
    bool Match(TokenType type);

    /// Consumes the current token if it matches; throws ParserException otherwise.
    Token Expect(TokenType type);

    /// Returns true if the cursor has reached END_OF_FILE.
    bool IsAtEnd() const;

    /// Returns true if the current token matches the given type.
    bool Check(TokenType type) const;

    // ── State ────────────────────────────────────────────────────────────
    std::vector<Token> tokens_;
    size_t pos_;
};

}  // namespace tinydb
