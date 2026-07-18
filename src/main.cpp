// ============================================================================
// TinyDB — Main Entry Point
// ============================================================================
// Initializes all database subsystems and launches the interactive SQL shell.
//
// System startup order:
//   1. DiskManager  — opens the database file
//   2. BufferPoolManager — creates in-memory page cache
//   3. Catalog — loads/creates table metadata
//   4. Shell — REPL for SQL input
//
// Shutdown flushes all dirty pages to ensure durability.

#include "tinydb/buffer/buffer_pool_manager.h"
#include "tinydb/catalog/catalog.h"
#include "tinydb/cli/shell.h"
#include "tinydb/storage/disk_manager.h"
#include "tinydb/utils/logger.h"
#include "tinydb/utils/types.h"

#include <iostream>
#include <memory>
#include <string>

int main(int argc, char* argv[]) {
    // ── Parse CLI arguments ──────────────────────────────────────────────
    std::string db_path = "tinydb.db";
    auto log_level = tinydb::LogLevel::INFO;
    uint32_t pool_size = tinydb::DEFAULT_POOL_SIZE;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if ((arg == "--db" || arg == "-d") && i + 1 < argc) {
            db_path = argv[++i];
        } else if ((arg == "--log-level" || arg == "-l") && i + 1 < argc) {
            std::string level = argv[++i];
            if (level == "debug")        log_level = tinydb::LogLevel::DEBUG;
            else if (level == "info")    log_level = tinydb::LogLevel::INFO;
            else if (level == "warning") log_level = tinydb::LogLevel::WARNING;
            else if (level == "error")   log_level = tinydb::LogLevel::ERROR;
        } else if ((arg == "--pool-size" || arg == "-p") && i + 1 < argc) {
            pool_size = static_cast<uint32_t>(std::stoul(argv[++i]));
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "TinyDB — A Lightweight SQL Database Engine\n\n"
                      << "Usage: tinydb [options]\n\n"
                      << "Options:\n"
                      << "  -d, --db <path>           Database file (default: tinydb.db)\n"
                      << "  -l, --log-level <level>   debug|info|warning|error (default: info)\n"
                      << "  -p, --pool-size <frames>  Buffer pool size in pages (default: 1024)\n"
                      << "  -h, --help                Show this help message\n";
            return 0;
        }
    }

    tinydb::Logger::Instance().SetLevel(tinydb::LogLevel::DEBUG);
    LOG_INFO("TinyDB v1.0.0 starting...");

    // ── Initialize subsystems ────────────────────────────────────────────
    try {
        auto disk_manager = std::make_unique<tinydb::DiskManager>(db_path);
        auto bpm = std::make_unique<tinydb::BufferPoolManager>(pool_size, disk_manager.get());
        auto catalog = std::make_unique<tinydb::Catalog>(bpm.get());

        // Load metadata from disk
        catalog->LoadFromDisk();

        // ── Launch interactive shell ─────────────────────────────────────
        tinydb::Shell shell(bpm.get(), catalog.get());
        shell.Run();

        // Shutdown: BufferPoolManager destructor flushes dirty pages
        LOG_INFO("TinyDB shutting down cleanly.");
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
