#pragma once

#include "tinydb/buffer/buffer_pool_manager.h"
#include "tinydb/catalog/catalog.h"

#include <string>

namespace tinydb {

// ============================================================================
// Shell — Interactive SQL REPL
// ============================================================================
// Provides the command-line interface for TinyDB. Supports:
//   - Multi-line SQL input (accumulates until ';')
//   - Meta-commands: .quit, .tables, .schema, .help, .stats
//   - Pretty-printed tabular output with column alignment
//   - Error recovery (exceptions are caught and displayed)

class Shell {
public:
    Shell(BufferPoolManager* bpm, Catalog* catalog);

    /// Starts the read-eval-print loop. Blocks until user quits.
    void Run();

private:
    /// Processes a complete SQL statement string.
    void ProcessInput(const std::string& input);

    /// Handles dot-commands (.quit, .tables, etc.)
    void HandleMetaCommand(const std::string& cmd);

    /// Pretty-prints a result set as an aligned table.
    void PrintTable(const std::vector<Record>& rows, const Schema& schema);

    /// Returns a string representation of a Value for display.
    static std::string ValueToString(const Value& val);

    BufferPoolManager* bpm_;
    Catalog* catalog_;
};

}  // namespace tinydb
