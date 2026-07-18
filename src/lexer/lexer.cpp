#include "tinydb/lexer/lexer.h"
#include "tinydb/utils/error.h"

#include <algorithm>
#include <cctype>

namespace tinydb {

// ============================================================================
// Static keyword map
// ============================================================================
// All SQL keywords are stored in uppercase. During lexing, identifiers are
// converted to uppercase before lookup. This gives us case-insensitive
// matching (SQL standard) with O(1) hash map performance.
//
// Note: BEGIN is mapped to BEGIN_TXN to avoid collision with C++ keywords
// in our enum, but the SQL input is still "BEGIN".

const std::unordered_map<std::string, TokenType> Lexer::keyword_map_ = {
    {"SELECT",   TokenType::SELECT},
    {"FROM",     TokenType::FROM},
    {"WHERE",    TokenType::WHERE},
    {"INSERT",   TokenType::INSERT},
    {"INTO",     TokenType::INTO},
    {"VALUES",   TokenType::VALUES},
    {"UPDATE",   TokenType::UPDATE},
    {"SET",      TokenType::SET},
    {"DELETE",   TokenType::DELETE},
    {"CREATE",   TokenType::CREATE},
    {"DROP",     TokenType::DROP},
    {"TABLE",    TokenType::TABLE},
    {"INDEX",    TokenType::INDEX},
    {"ON",       TokenType::ON},
    {"ORDER",    TokenType::ORDER},
    {"BY",       TokenType::BY},
    {"ASC",      TokenType::ASC},
    {"DESC",     TokenType::DESC},
    {"LIMIT",    TokenType::LIMIT},
    {"AND",      TokenType::AND},
    {"OR",       TokenType::OR},
    {"NOT",      TokenType::NOT},
    {"BEGIN",    TokenType::BEGIN_TXN},
    {"COMMIT",   TokenType::COMMIT},
    {"ROLLBACK", TokenType::ROLLBACK},
    {"PRIMARY",  TokenType::PRIMARY},
    {"KEY",      TokenType::KEY},
    {"COUNT",    TokenType::COUNT},
    {"MIN",      TokenType::MIN},
    {"MAX",      TokenType::MAX},
    {"AVG",      TokenType::AVG},
    {"SUM",      TokenType::SUM},
    {"INT",      TokenType::INT_TYPE},
    {"INTEGER",  TokenType::INT_TYPE},
    {"DOUBLE",   TokenType::DOUBLE_TYPE},
    {"FLOAT",    TokenType::DOUBLE_TYPE},
    {"BOOLEAN",  TokenType::BOOLEAN_TYPE},
    {"BOOL",     TokenType::BOOLEAN_TYPE},
    {"TEXT",     TokenType::TEXT_TYPE},
    {"VARCHAR",  TokenType::VARCHAR_TYPE},
    {"TRUE",     TokenType::TRUE_LITERAL},
    {"FALSE",    TokenType::FALSE_LITERAL},
    {"NULL",     TokenType::NULL_LITERAL},
};

// ============================================================================
// Constructor
// ============================================================================

Lexer::Lexer(const std::string& source)
    : source_(source), pos_(0), line_(1), column_(1) {}

// ============================================================================
// Public API
// ============================================================================

Token Lexer::NextToken() {
    SkipWhitespaceAndComments();

    if (IsAtEnd()) {
        return MakeToken(TokenType::END_OF_FILE, "");
    }

    char c = Peek();

    // Identifiers and keywords start with a letter or underscore
    if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
        return ReadIdentifierOrKeyword();
    }

    // Numeric literals start with a digit
    if (std::isdigit(static_cast<unsigned char>(c))) {
        return ReadNumber();
    }

    // String literals start with a quote
    if (c == '\'' || c == '"') {
        return ReadString();
    }

    // Single-character tokens and multi-character operators
    switch (c) {
        case '(': Advance(); return MakeToken(TokenType::LPAREN, "(");
        case ')': Advance(); return MakeToken(TokenType::RPAREN, ")");
        case ',': Advance(); return MakeToken(TokenType::COMMA, ",");
        case ';': Advance(); return MakeToken(TokenType::SEMICOLON, ";");
        case '*': Advance(); return MakeToken(TokenType::STAR, "*");
        case '.': Advance(); return MakeToken(TokenType::DOT, ".");
        case '+': Advance(); return MakeToken(TokenType::PLUS, "+");
        case '-': Advance(); return MakeToken(TokenType::MINUS, "-");
        case '/': Advance(); return MakeToken(TokenType::SLASH, "/");

        // Operators that may be single or double character
        case '=': case '!': case '<': case '>':
            return ReadOperator();

        default:
            throw LexerException(
                "Unrecognized character '" + std::string(1, c) + "'",
                line_, column_);
    }
}

std::vector<Token> Lexer::Tokenize() {
    std::vector<Token> tokens;
    while (true) {
        Token token = NextToken();
        tokens.push_back(token);
        if (token.type == TokenType::END_OF_FILE) {
            break;
        }
    }
    return tokens;
}

// ============================================================================
// Character-level helpers
// ============================================================================

char Lexer::Peek() const {
    if (IsAtEnd()) return '\0';
    return source_[pos_];
}

char Lexer::PeekNext() const {
    if (pos_ + 1 >= source_.size()) return '\0';
    return source_[pos_ + 1];
}

char Lexer::Advance() {
    char c = source_[pos_];
    pos_++;
    if (c == '\n') {
        line_++;
        column_ = 1;
    } else {
        column_++;
    }
    return c;
}

bool Lexer::IsAtEnd() const {
    return pos_ >= source_.size();
}

void Lexer::SkipWhitespaceAndComments() {
    while (!IsAtEnd()) {
        char c = Peek();

        // Skip whitespace
        if (std::isspace(static_cast<unsigned char>(c))) {
            Advance();
            continue;
        }

        // Skip single-line comments: -- until end of line
        if (c == '-' && PeekNext() == '-') {
            Advance(); // consume first -
            Advance(); // consume second -
            while (!IsAtEnd() && Peek() != '\n') {
                Advance();
            }
            continue;
        }

        break;
    }
}

// ============================================================================
// Token readers
// ============================================================================

Token Lexer::ReadIdentifierOrKeyword() {
    size_t start_col = column_;
    std::string identifier;

    // Identifiers: [a-zA-Z_][a-zA-Z0-9_]*
    while (!IsAtEnd()) {
        char c = Peek();
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') {
            identifier += Advance();
        } else {
            break;
        }
    }

    // Check if it's a keyword (case-insensitive)
    std::string upper = identifier;
    std::transform(upper.begin(), upper.end(), upper.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });

    auto it = keyword_map_.find(upper);
    if (it != keyword_map_.end()) {
        return Token(it->second, identifier, line_, start_col);
    }

    return Token(TokenType::IDENTIFIER, identifier, line_, start_col);
}

Token Lexer::ReadNumber() {
    size_t start_col = column_;
    std::string number;
    bool has_dot = false;

    while (!IsAtEnd()) {
        char c = Peek();
        if (std::isdigit(static_cast<unsigned char>(c))) {
            number += Advance();
        } else if (c == '.' && !has_dot) {
            // Look ahead to distinguish 3.14 (double) from table.column (dot)
            if (std::isdigit(static_cast<unsigned char>(PeekNext()))) {
                has_dot = true;
                number += Advance(); // consume '.'
            } else {
                break; // It's a dot separator, not a decimal point
            }
        } else {
            break;
        }
    }

    TokenType type = has_dot ? TokenType::DOUBLE_LITERAL : TokenType::INTEGER_LITERAL;
    return Token(type, number, line_, start_col);
}

Token Lexer::ReadString() {
    size_t start_line = line_;
    size_t start_col = column_;
    char quote = Advance(); // consume opening quote (' or ")
    std::string content;

    while (!IsAtEnd()) {
        char c = Peek();

        if (c == '\\') {
            // Escape sequence handling
            Advance(); // consume backslash
            if (IsAtEnd()) {
                throw LexerException("Unterminated string literal",
                                     start_line, start_col);
            }
            char escaped = Advance();
            switch (escaped) {
                case '\\': content += '\\'; break;
                case '\'': content += '\''; break;
                case '"':  content += '"';  break;
                case 'n':  content += '\n'; break;
                case 't':  content += '\t'; break;
                default:
                    // Unknown escape — include literally
                    content += '\\';
                    content += escaped;
                    break;
            }
        } else if (c == quote) {
            Advance(); // consume closing quote
            return Token(TokenType::STRING_LITERAL, content, start_line, start_col);
        } else {
            content += Advance();
        }
    }

    throw LexerException("Unterminated string literal", start_line, start_col);
}

Token Lexer::ReadOperator() {
    size_t start_col = column_;
    char c = Advance();

    switch (c) {
        case '=':
            return Token(TokenType::EQ, "=", line_, start_col);

        case '!':
            if (!IsAtEnd() && Peek() == '=') {
                Advance(); // consume '='
                return Token(TokenType::NEQ, "!=", line_, start_col);
            }
            throw LexerException("Expected '=' after '!'", line_, start_col);

        case '<':
            if (!IsAtEnd() && Peek() == '=') {
                Advance();
                return Token(TokenType::LTE, "<=", line_, start_col);
            }
            if (!IsAtEnd() && Peek() == '>') {
                Advance(); // SQL-style not-equal: <>
                return Token(TokenType::NEQ, "<>", line_, start_col);
            }
            return Token(TokenType::LT, "<", line_, start_col);

        case '>':
            if (!IsAtEnd() && Peek() == '=') {
                Advance();
                return Token(TokenType::GTE, ">=", line_, start_col);
            }
            return Token(TokenType::GT, ">", line_, start_col);

        default:
            throw LexerException(
                "Unexpected operator character '" + std::string(1, c) + "'",
                line_, start_col);
    }
}

Token Lexer::MakeToken(TokenType type, const std::string& value) const {
    return Token(type, value, line_, column_);
}

}  // namespace tinydb
