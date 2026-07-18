#include "tinydb/parser/parser.h"
#include "tinydb/utils/error.h"

#include <algorithm>

namespace tinydb {

// ============================================================================
// Constructor
// ============================================================================

Parser::Parser(const std::vector<Token>& tokens)
    : tokens_(tokens), pos_(0) {}

// ============================================================================
// Public API
// ============================================================================

std::unique_ptr<Statement> Parser::Parse() {
    auto stmt = ParseStatement();
    // Optional trailing semicolon
    Match(TokenType::SEMICOLON);
    return stmt;
}

std::vector<std::unique_ptr<Statement>> Parser::ParseAll() {
    std::vector<std::unique_ptr<Statement>> statements;

    while (!IsAtEnd()) {
        // Skip stray semicolons between statements
        while (Match(TokenType::SEMICOLON)) {}
        if (IsAtEnd()) break;

        statements.push_back(ParseStatement());

        // Optional semicolon after each statement
        Match(TokenType::SEMICOLON);
    }

    return statements;
}

// ============================================================================
// Statement Dispatch
// ============================================================================

std::unique_ptr<Statement> Parser::ParseStatement() {
    const Token& tok = Peek();

    switch (tok.type) {
        case TokenType::CREATE: {
            Advance();
            if (Check(TokenType::TABLE)) {
                return ParseCreateTable();
            } else if (Check(TokenType::INDEX)) {
                return ParseCreateIndex();
            }
            throw ParserException("Expected TABLE or INDEX after CREATE",
                                  tok.line, tok.column);
        }
        case TokenType::DROP:
            Advance();
            return ParseDropTable();

        case TokenType::INSERT:
            Advance();
            return ParseInsert();

        case TokenType::DELETE:
            Advance();
            return ParseDelete();

        case TokenType::UPDATE:
            Advance();
            return ParseUpdate();

        case TokenType::SELECT:
            Advance();
            return ParseSelect();

        case TokenType::BEGIN_TXN:
            Advance();
            return std::make_unique<BeginStatement>();

        case TokenType::COMMIT:
            Advance();
            return std::make_unique<CommitStatement>();

        case TokenType::ROLLBACK:
            Advance();
            return std::make_unique<RollbackStatement>();

        default:
            throw ParserException(
                "Unexpected token '" + tok.value + "', expected SQL statement",
                tok.line, tok.column);
    }
}

// ============================================================================
// CREATE TABLE table_name (col1 TYPE, col2 TYPE, ...)
// ============================================================================

std::unique_ptr<Statement> Parser::ParseCreateTable() {
    Expect(TokenType::TABLE);

    Token name_tok = Expect(TokenType::IDENTIFIER);
    std::string table_name = name_tok.value;

    Expect(TokenType::LPAREN);

    std::vector<ColumnDef> columns;
    columns.push_back(ParseColumnDef());

    while (Match(TokenType::COMMA)) {
        columns.push_back(ParseColumnDef());
    }

    Expect(TokenType::RPAREN);

    return std::make_unique<CreateTableStatement>(std::move(table_name),
                                                   std::move(columns));
}

ColumnDef Parser::ParseColumnDef() {
    Token name_tok = Expect(TokenType::IDENTIFIER);
    uint32_t max_length = 0;
    DataType type = ParseDataType(max_length);
    return ColumnDef(name_tok.value, type, max_length);
}

DataType Parser::ParseDataType(uint32_t& max_length) {
    const Token& tok = Peek();
    max_length = 0;

    switch (tok.type) {
        case TokenType::INT_TYPE:
            Advance();
            return DataType::INTEGER;

        case TokenType::DOUBLE_TYPE:
            Advance();
            return DataType::DOUBLE;

        case TokenType::BOOLEAN_TYPE:
            Advance();
            return DataType::BOOLEAN;

        case TokenType::TEXT_TYPE:
            Advance();
            return DataType::TEXT;

        case TokenType::VARCHAR_TYPE: {
            Advance();
            Expect(TokenType::LPAREN);
            Token len_tok = Expect(TokenType::INTEGER_LITERAL);
            max_length = static_cast<uint32_t>(std::stoul(len_tok.value));
            Expect(TokenType::RPAREN);
            return DataType::VARCHAR;
        }

        default:
            throw ParserException(
                "Expected data type (INT, DOUBLE, BOOLEAN, TEXT, VARCHAR), got '" +
                tok.value + "'",
                tok.line, tok.column);
    }
}

// ============================================================================
// DROP TABLE table_name
// ============================================================================

std::unique_ptr<Statement> Parser::ParseDropTable() {
    Expect(TokenType::TABLE);
    Token name_tok = Expect(TokenType::IDENTIFIER);
    return std::make_unique<DropTableStatement>(name_tok.value);
}

// ============================================================================
// CREATE INDEX idx_name ON table_name (column_name)
// ============================================================================

std::unique_ptr<Statement> Parser::ParseCreateIndex() {
    Expect(TokenType::INDEX);
    Token idx_tok = Expect(TokenType::IDENTIFIER);
    Expect(TokenType::ON);
    Token table_tok = Expect(TokenType::IDENTIFIER);
    Expect(TokenType::LPAREN);
    Token col_tok = Expect(TokenType::IDENTIFIER);
    Expect(TokenType::RPAREN);

    return std::make_unique<CreateIndexStatement>(
        idx_tok.value, table_tok.value, col_tok.value);
}

// ============================================================================
// INSERT INTO table_name VALUES (v1, v2), (v3, v4), ...
// ============================================================================

std::unique_ptr<Statement> Parser::ParseInsert() {
    Expect(TokenType::INTO);
    Token name_tok = Expect(TokenType::IDENTIFIER);
    Expect(TokenType::VALUES);

    std::vector<std::vector<std::unique_ptr<Expression>>> all_values;

    // Parse first value tuple
    Expect(TokenType::LPAREN);
    all_values.push_back(ParseExpressionList());
    Expect(TokenType::RPAREN);

    // Parse additional value tuples separated by commas
    while (Match(TokenType::COMMA)) {
        Expect(TokenType::LPAREN);
        all_values.push_back(ParseExpressionList());
        Expect(TokenType::RPAREN);
    }

    return std::make_unique<InsertStatement>(name_tok.value,
                                              std::move(all_values));
}

// ============================================================================
// DELETE FROM table_name [WHERE condition]
// ============================================================================

std::unique_ptr<Statement> Parser::ParseDelete() {
    Expect(TokenType::FROM);
    Token name_tok = Expect(TokenType::IDENTIFIER);

    std::unique_ptr<Expression> where;
    if (Match(TokenType::WHERE)) {
        where = ParseExpression();
    }

    return std::make_unique<DeleteStatement>(name_tok.value, std::move(where));
}

// ============================================================================
// UPDATE table_name SET col1 = val1, col2 = val2 [WHERE condition]
// ============================================================================

std::unique_ptr<Statement> Parser::ParseUpdate() {
    Token name_tok = Expect(TokenType::IDENTIFIER);
    Expect(TokenType::SET);

    std::vector<Assignment> assignments;

    // Parse first assignment
    Token col_tok = Expect(TokenType::IDENTIFIER);
    Expect(TokenType::EQ);
    auto val = ParseExpression();
    assignments.emplace_back(col_tok.value, std::move(val));

    // Parse additional assignments
    while (Match(TokenType::COMMA)) {
        col_tok = Expect(TokenType::IDENTIFIER);
        Expect(TokenType::EQ);
        val = ParseExpression();
        assignments.emplace_back(col_tok.value, std::move(val));
    }

    std::unique_ptr<Expression> where;
    if (Match(TokenType::WHERE)) {
        where = ParseExpression();
    }

    return std::make_unique<UpdateStatement>(
        name_tok.value, std::move(assignments), std::move(where));
}

// ============================================================================
// SELECT [* | columns] FROM table [WHERE] [ORDER BY] [LIMIT]
// ============================================================================

std::unique_ptr<Statement> Parser::ParseSelect() {
    auto stmt = std::make_unique<SelectStatement>();

    // Parse select list: * or column expressions
    if (Match(TokenType::STAR)) {
        stmt->select_all = true;
    } else {
        stmt->select_all = false;
        stmt->columns.push_back(ParseExpression());
        while (Match(TokenType::COMMA)) {
            stmt->columns.push_back(ParseExpression());
        }
    }

    // FROM clause
    Expect(TokenType::FROM);
    Token table_tok = Expect(TokenType::IDENTIFIER);
    stmt->from_table = table_tok.value;

    // Optional WHERE clause
    if (Match(TokenType::WHERE)) {
        stmt->where_clause = ParseExpression();
    }

    // Optional ORDER BY clause
    if (Match(TokenType::ORDER)) {
        Expect(TokenType::BY);
        do {
            Token col_tok = Expect(TokenType::IDENTIFIER);
            bool ascending = true;
            if (Match(TokenType::ASC)) {
                ascending = true;
            } else if (Match(TokenType::DESC)) {
                ascending = false;
            }
            stmt->order_by.emplace_back(col_tok.value, ascending);
        } while (Match(TokenType::COMMA));
    }

    // Optional LIMIT clause
    if (Match(TokenType::LIMIT)) {
        Token limit_tok = Expect(TokenType::INTEGER_LITERAL);
        stmt->limit = std::stoll(limit_tok.value);
    }

    return stmt;
}

// ============================================================================
// Expression Parsing — Precedence Climbing via Recursive Descent
// ============================================================================
// Precedence (lowest to highest):
//   OR → AND → Comparison (=, !=, <, >, <=, >=) → Additive (+, -) → Primary

std::unique_ptr<Expression> Parser::ParseExpression() {
    return ParseOrExpr();
}

std::unique_ptr<Expression> Parser::ParseOrExpr() {
    auto left = ParseAndExpr();

    while (Match(TokenType::OR)) {
        auto right = ParseAndExpr();
        left = std::make_unique<BinaryExpression>(
            std::move(left), "OR", std::move(right));
    }

    return left;
}

std::unique_ptr<Expression> Parser::ParseAndExpr() {
    auto left = ParseComparison();

    while (Match(TokenType::AND)) {
        auto right = ParseComparison();
        left = std::make_unique<BinaryExpression>(
            std::move(left), "AND", std::move(right));
    }

    return left;
}

std::unique_ptr<Expression> Parser::ParseComparison() {
    auto left = ParseAdditive();

    // Check for comparison operators
    const Token& tok = Peek();
    std::string op;
    switch (tok.type) {
        case TokenType::EQ:  op = "=";  break;
        case TokenType::NEQ: op = "!="; break;
        case TokenType::LT:  op = "<";  break;
        case TokenType::GT:  op = ">";  break;
        case TokenType::LTE: op = "<="; break;
        case TokenType::GTE: op = ">="; break;
        default: return left; // No comparison operator — return left as-is
    }

    Advance(); // consume operator
    auto right = ParseAdditive();
    return std::make_unique<BinaryExpression>(
        std::move(left), op, std::move(right));
}

std::unique_ptr<Expression> Parser::ParseAdditive() {
    auto left = ParsePrimary();

    while (Check(TokenType::PLUS) || Check(TokenType::MINUS)) {
        std::string op = (Peek().type == TokenType::PLUS) ? "+" : "-";
        Advance();
        auto right = ParsePrimary();
        left = std::make_unique<BinaryExpression>(
            std::move(left), op, std::move(right));
    }

    return left;
}

std::unique_ptr<Expression> Parser::ParsePrimary() {
    const Token& tok = Peek();

    // Integer literal
    if (tok.type == TokenType::INTEGER_LITERAL) {
        Advance();
        return std::make_unique<LiteralExpression>(
            Value{std::stoll(tok.value)});
    }

    // Double literal
    if (tok.type == TokenType::DOUBLE_LITERAL) {
        Advance();
        return std::make_unique<LiteralExpression>(
            Value{std::stod(tok.value)});
    }

    // String literal
    if (tok.type == TokenType::STRING_LITERAL) {
        Advance();
        return std::make_unique<LiteralExpression>(
            Value{tok.value});
    }

    // Boolean literals
    if (tok.type == TokenType::TRUE_LITERAL) {
        Advance();
        return std::make_unique<LiteralExpression>(Value{true});
    }
    if (tok.type == TokenType::FALSE_LITERAL) {
        Advance();
        return std::make_unique<LiteralExpression>(Value{false});
    }

    // NULL literal
    if (tok.type == TokenType::NULL_LITERAL) {
        Advance();
        return std::make_unique<LiteralExpression>(Value{std::monostate{}});
    }

    // NOT unary operator
    if (tok.type == TokenType::NOT) {
        Advance();
        auto operand = ParsePrimary();
        return std::make_unique<UnaryExpression>("NOT", std::move(operand));
    }

    // Unary minus
    if (tok.type == TokenType::MINUS) {
        Advance();
        auto operand = ParsePrimary();
        return std::make_unique<UnaryExpression>("-", std::move(operand));
    }

    // Parenthesized expression
    if (tok.type == TokenType::LPAREN) {
        Advance();
        auto expr = ParseExpression();
        Expect(TokenType::RPAREN);
        return expr;
    }

    // Aggregate functions: COUNT, MIN, MAX, AVG, SUM
    if (tok.type == TokenType::COUNT) {
        Advance();
        return ParseAggregate(AggFunc::COUNT);
    }
    if (tok.type == TokenType::MIN) {
        Advance();
        return ParseAggregate(AggFunc::MIN);
    }
    if (tok.type == TokenType::MAX) {
        Advance();
        return ParseAggregate(AggFunc::MAX);
    }
    if (tok.type == TokenType::AVG) {
        Advance();
        return ParseAggregate(AggFunc::AVG);
    }
    if (tok.type == TokenType::SUM) {
        Advance();
        return ParseAggregate(AggFunc::SUM);
    }

    // Identifier (column reference, possibly qualified: table.column)
    if (tok.type == TokenType::IDENTIFIER) {
        Token id_tok = Advance();

        // Check for qualified name: table.column
        if (Match(TokenType::DOT)) {
            Token col_tok = Expect(TokenType::IDENTIFIER);
            return std::make_unique<ColumnExpression>(id_tok.value, col_tok.value);
        }

        return std::make_unique<ColumnExpression>(id_tok.value);
    }

    // Star in select context (e.g., COUNT(*) was handled above, this is
    // for cases where * appears as a primary expression)
    if (tok.type == TokenType::STAR) {
        Advance();
        return std::make_unique<ColumnExpression>("*");
    }

    throw ParserException(
        "Unexpected token '" + tok.value + "' in expression",
        tok.line, tok.column);
}

// ============================================================================
// Aggregate: FUNC( * | expression )
// ============================================================================

std::unique_ptr<Expression> Parser::ParseAggregate(AggFunc func) {
    Expect(TokenType::LPAREN);

    if (Match(TokenType::STAR)) {
        Expect(TokenType::RPAREN);
        return std::make_unique<AggregateExpression>(
            func, nullptr, /*is_star=*/true);
    }

    auto arg = ParseExpression();
    Expect(TokenType::RPAREN);
    return std::make_unique<AggregateExpression>(
        func, std::move(arg), /*is_star=*/false);
}

// ============================================================================
// Helper: parse comma-separated expression list
// ============================================================================

std::vector<std::unique_ptr<Expression>> Parser::ParseExpressionList() {
    std::vector<std::unique_ptr<Expression>> exprs;
    exprs.push_back(ParseExpression());

    while (Match(TokenType::COMMA)) {
        exprs.push_back(ParseExpression());
    }

    return exprs;
}

// ============================================================================
// Token Navigation
// ============================================================================

const Token& Parser::Peek() const {
    return tokens_[pos_];
}

Token Parser::Advance() {
    Token tok = tokens_[pos_];
    if (!IsAtEnd()) {
        pos_++;
    }
    return tok;
}

bool Parser::Match(TokenType type) {
    if (Check(type)) {
        Advance();
        return true;
    }
    return false;
}

Token Parser::Expect(TokenType type) {
    if (Check(type)) {
        return Advance();
    }

    const Token& tok = Peek();
    throw ParserException(
        "Expected " + TokenTypeToString(type) + ", got '" + tok.value +
        "' (" + TokenTypeToString(tok.type) + ")",
        tok.line, tok.column);
}

bool Parser::IsAtEnd() const {
    return pos_ >= tokens_.size() ||
           tokens_[pos_].type == TokenType::END_OF_FILE;
}

bool Parser::Check(TokenType type) const {
    if (IsAtEnd()) return false;
    return tokens_[pos_].type == type;
}

}  // namespace tinydb
