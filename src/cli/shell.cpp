#include "tinydb/cli/shell.h"
#include "tinydb/executor/executor.h"
#include "tinydb/lexer/lexer.h"
#include "tinydb/optimizer/optimizer.h"
#include "tinydb/parser/parser.h"
#include "tinydb/planner/planner.h"
#include "tinydb/utils/error.h"
#include "tinydb/utils/logger.h"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>

namespace tinydb {

Shell::Shell(BufferPoolManager* bpm, Catalog* catalog)
    : bpm_(bpm), catalog_(catalog) {}

// ============================================================================
// Run — Main REPL Loop
// ============================================================================

void Shell::Run() {
    std::cout << R"(
  ╔═══════════════════════════════════════════╗
  ║             TinyDB v1.0.0                ║
  ║   A Lightweight SQL Database Engine       ║
  ║   Built from scratch in Modern C++17      ║
  ╚═══════════════════════════════════════════╝
)" << std::endl;
    std::cout << "  Type .help for usage information.\n" << std::endl;

    std::string line;
    std::string accumulated;

    while (true) {
        // Show different prompt for continuation lines
        if (accumulated.empty()) {
            std::cout << "tinydb> ";
        } else {
            std::cout << "   ...> ";
        }

        if (!std::getline(std::cin, line)) {
            // EOF (Ctrl+D)
            std::cout << std::endl;
            break;
        }

        // Trim whitespace
        size_t start = line.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) continue;
        line = line.substr(start);
        size_t end = line.find_last_not_of(" \t\r\n");
        if (end != std::string::npos) line = line.substr(0, end + 1);

        if (line.empty()) continue;

        // Meta-commands start with '.'
        if (accumulated.empty() && !line.empty() && line[0] == '.') {
            HandleMetaCommand(line);
            continue;
        }

        // Accumulate multi-line input
        accumulated += " " + line;

        // Check if statement is complete (ends with ';')
        if (line.back() == ';') {
            ProcessInput(accumulated);
            accumulated.clear();
        }
    }

    std::cout << "Goodbye!" << std::endl;
}

// ============================================================================
// ProcessInput — Full SQL Pipeline: Lex → Parse → Plan → Optimize → Execute
// ============================================================================

void Shell::ProcessInput(const std::string& input) {
    try {
        // Step 1: Tokenize
        Lexer lexer(input);
        auto tokens = lexer.Tokenize();

        // Step 2: Parse
        Parser parser(tokens);
        auto statements = parser.ParseAll();

        Planner planner(catalog_);
        Optimizer optimizer(catalog_);
        ExecutionContext ctx{catalog_, bpm_};
        Executor executor(ctx);

        for (auto& stmt : statements) {
            // Handle transaction statements directly
            if (dynamic_cast<BeginStatement*>(stmt.get()) ||
                dynamic_cast<CommitStatement*>(stmt.get()) ||
                dynamic_cast<RollbackStatement*>(stmt.get())) {
                std::cout << "Transaction control acknowledged." << std::endl;
                continue;
            }

            // Step 3: Create logical plan (takes ownership of AST)
            auto plan = planner.CreatePlan(std::move(stmt));

            // Step 4: Optimize
            plan = optimizer.Optimize(std::move(plan));

            // Step 5: Execute
            auto result = executor.Execute(plan.get());

            // Step 6: Display results
            if (result.is_query) {
                PrintTable(result.rows, result.output_schema);
            } else {
                std::cout << result.message << std::endl;
            }
        }
    } catch (const LexerException& e) {
        std::cerr << "Lexer error: " << e.what() << std::endl;
    } catch (const ParserException& e) {
        std::cerr << "Parse error: " << e.what() << std::endl;
    } catch (const CatalogException& e) {
        std::cerr << "Catalog error: " << e.what() << std::endl;
    } catch (const StorageException& e) {
        std::cerr << "Storage error: " << e.what() << std::endl;
    } catch (const ExecutionException& e) {
        std::cerr << "Execution error: " << e.what() << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
    }
}

// ============================================================================
// Meta-Commands
// ============================================================================

void Shell::HandleMetaCommand(const std::string& cmd) {
    if (cmd == ".quit" || cmd == ".exit") {
        std::cout << "Goodbye!" << std::endl;
        std::exit(0);
    }

    if (cmd == ".tables") {
        auto names = catalog_->GetTableNames();
        if (names.empty()) {
            std::cout << "(no tables)" << std::endl;
        } else {
            std::sort(names.begin(), names.end());
            for (const auto& name : names) {
                std::cout << "  " << name << std::endl;
            }
        }
        return;
    }

    if (cmd.substr(0, 7) == ".schema") {
        std::string table_name = cmd.length() > 8 ? cmd.substr(8) : "";

        // Trim
        size_t s = table_name.find_first_not_of(" \t");
        if (s != std::string::npos) table_name = table_name.substr(s);
        size_t e = table_name.find_last_not_of(" \t");
        if (e != std::string::npos) table_name = table_name.substr(0, e + 1);

        if (table_name.empty()) {
            std::cout << "Usage: .schema <table_name>" << std::endl;
            return;
        }

        TableInfo* info = catalog_->GetTable(table_name);
        if (!info) {
            std::cout << "Table '" << table_name << "' not found." << std::endl;
            return;
        }

        std::cout << "CREATE TABLE " << table_name << " (" << std::endl;
        const auto& columns = info->schema.GetColumns();
        for (size_t i = 0; i < columns.size(); ++i) {
            std::cout << "  " << columns[i].name << " ";
            switch (columns[i].type) {
                case DataType::INTEGER: std::cout << "INT"; break;
                case DataType::DOUBLE:  std::cout << "DOUBLE"; break;
                case DataType::BOOLEAN: std::cout << "BOOLEAN"; break;
                case DataType::TEXT:    std::cout << "TEXT"; break;
                case DataType::VARCHAR:
                    std::cout << "VARCHAR(" << columns[i].max_length << ")";
                    break;
            }
            if (i < columns.size() - 1) std::cout << ",";
            std::cout << std::endl;
        }
        std::cout << ");" << std::endl;
        return;
    }

    if (cmd == ".stats") {
        std::cout << "Buffer Pool Statistics:" << std::endl;
        std::cout << "  Pool size:  " << bpm_->GetPoolSize() << " frames ("
                  << bpm_->GetPoolSize() * PAGE_SIZE / 1024 << " KB)" << std::endl;
        std::cout << "  Cache hits: " << bpm_->GetHitCount() << std::endl;
        std::cout << "  Cache misses: " << bpm_->GetMissCount() << std::endl;
        std::cout << "  Hit ratio:  " << std::fixed << std::setprecision(2)
                  << bpm_->GetHitRatio() * 100.0 << "%" << std::endl;
        return;
    }

    if (cmd == ".help") {
        std::cout << R"(
TinyDB Commands:
  SQL Statements (end with ';'):
    CREATE TABLE name (col1 TYPE, col2 TYPE, ...);
    DROP TABLE name;
    INSERT INTO name VALUES (v1, v2, ...), (v3, v4, ...);
    SELECT * FROM name [WHERE cond] [ORDER BY col [ASC|DESC]] [LIMIT n];
    UPDATE name SET col = val [WHERE cond];
    DELETE FROM name [WHERE cond];
    CREATE INDEX idx ON table (column);

  Supported Types: INT, DOUBLE, BOOLEAN, TEXT, VARCHAR(n)

  Meta-Commands:
    .tables           List all tables
    .schema <table>   Show table schema
    .stats            Show buffer pool statistics
    .help             Show this help message
    .quit             Exit TinyDB
)" << std::endl;
        return;
    }

    std::cout << "Unknown command: " << cmd << ". Type .help for usage." << std::endl;
}

// ============================================================================
// PrintTable — Pretty-Printed Aligned Table Output
// ============================================================================

void Shell::PrintTable(const std::vector<Record>& rows, const Schema& schema) {
    const auto& columns = schema.GetColumns();
    size_t num_cols = columns.size();

    if (num_cols == 0) {
        std::cout << "(empty result)" << std::endl;
        return;
    }

    // Calculate column widths
    std::vector<size_t> widths(num_cols);
    for (size_t i = 0; i < num_cols; ++i) {
        widths[i] = columns[i].name.length();
    }

    // Consider data widths
    for (const auto& row : rows) {
        for (size_t i = 0; i < num_cols && i < row.GetColumnCount(); ++i) {
            size_t val_len = ValueToString(row.GetValue(i)).length();
            widths[i] = std::max(widths[i], val_len);
        }
    }

    // Cap column width at a reasonable maximum
    for (auto& w : widths) {
        w = std::min(w, static_cast<size_t>(40));
    }

    // Print separator line
    auto print_separator = [&]() {
        std::cout << "+";
        for (size_t i = 0; i < num_cols; ++i) {
            std::cout << std::string(widths[i] + 2, '-') << "+";
        }
        std::cout << std::endl;
    };

    // Print header
    print_separator();
    std::cout << "|";
    for (size_t i = 0; i < num_cols; ++i) {
        std::cout << " " << std::left << std::setw(static_cast<int>(widths[i]))
                  << columns[i].name << " |";
    }
    std::cout << std::endl;
    print_separator();

    // Print rows
    for (const auto& row : rows) {
        std::cout << "|";
        for (size_t i = 0; i < num_cols; ++i) {
            std::string val = (i < row.GetColumnCount())
                ? ValueToString(row.GetValue(i))
                : "NULL";
            // Truncate if too wide
            if (val.length() > widths[i]) {
                val = val.substr(0, widths[i] - 3) + "...";
            }
            std::cout << " " << std::left << std::setw(static_cast<int>(widths[i]))
                      << val << " |";
        }
        std::cout << std::endl;
    }

    print_separator();
    std::cout << rows.size() << " row(s) returned." << std::endl;
}

// ============================================================================
// ValueToString
// ============================================================================

std::string Shell::ValueToString(const Value& val) {
    if (IsNull(val)) return "NULL";
    if (std::holds_alternative<int64_t>(val))
        return std::to_string(std::get<int64_t>(val));
    if (std::holds_alternative<double>(val)) {
        std::ostringstream oss;
        oss << std::get<double>(val);
        return oss.str();
    }
    if (std::holds_alternative<bool>(val))
        return std::get<bool>(val) ? "true" : "false";
    if (std::holds_alternative<std::string>(val))
        return std::get<std::string>(val);
    return "?";
}

}  // namespace tinydb
