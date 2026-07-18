#pragma once

#include <iostream>
#include <mutex>
#include <string>
#include <sstream>
#include <chrono>
#include <iomanip>

namespace tinydb {

// ============================================================================
// Log Levels
// ============================================================================

enum class LogLevel : uint8_t {
    DEBUG   = 0,
    INFO    = 1,
    WARNING = 2,
    ERROR   = 3
};

inline std::string LogLevelToString(LogLevel level) {
    switch (level) {
        case LogLevel::DEBUG:   return "DEBUG";
        case LogLevel::INFO:    return "INFO";
        case LogLevel::WARNING: return "WARN";
        case LogLevel::ERROR:   return "ERROR";
    }
    return "UNKNOWN";
}

// ============================================================================
// Logger — Thread-Safe Singleton
// ============================================================================
// Design decision: Singleton via Meyer's idiom (static local variable).
// This is thread-safe in C++11+ (§6.7 [stmt.dcl] guarantees it).
//
// Why not a global variable? Singletons with controlled initialization
// avoid the "static initialization order fiasco" — a classic C++ pitfall
// where globals in different translation units initialize in undefined order.
//
// Why not dependency injection? For logging specifically, DI adds ceremony
// without benefit. Every module needs logging, and the logger has no
// interesting state to mock in tests.

class Logger {
public:
    /// Returns the singleton logger instance.
    static Logger& Instance() {
        static Logger instance;
        return instance;
    }

    /// Sets the minimum log level. Messages below this level are discarded.
    void SetLevel(LogLevel level) {
        std::lock_guard<std::mutex> lock(mutex_);
        min_level_ = level;
    }

    /// Returns the current minimum log level.
    LogLevel GetLevel() const { return min_level_; }

    /// Sets the output stream (default: std::cerr).
    void SetOutput(std::ostream& out) {
        std::lock_guard<std::mutex> lock(mutex_);
        output_ = &out;
    }

    /// Logs a message at the given level. Thread-safe.
    void Log(LogLevel level, const std::string& file, int line,
             const std::string& message) {
        if (level < min_level_) return;

        std::lock_guard<std::mutex> lock(mutex_);

        // Timestamp in ISO 8601 format for easy parsing
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()) % 1000;

        // Extract just the filename from the full path for readability
        std::string filename = file;
        auto pos = filename.find_last_of("/\\");
        if (pos != std::string::npos) {
            filename = filename.substr(pos + 1);
        }

        *output_ << std::put_time(std::localtime(&time), "%Y-%m-%d %H:%M:%S")
                  << '.' << std::setfill('0') << std::setw(3) << ms.count()
                  << " [" << LogLevelToString(level) << "] "
                  << filename << ":" << line << " — "
                  << message << '\n';
    }

    // Delete copy/move to enforce singleton semantics
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
    Logger(Logger&&) = delete;
    Logger& operator=(Logger&&) = delete;

private:
    Logger() : min_level_(LogLevel::INFO), output_(&std::cerr) {}

    LogLevel min_level_;
    std::ostream* output_;
    std::mutex mutex_;
};

}  // namespace tinydb

// ============================================================================
// Convenience macros
// ============================================================================
// Macros are justified here because __FILE__ and __LINE__ must be expanded
// at the call site, not inside a helper function. This is one of the few
// legitimate uses of macros in modern C++.

#define LOG_DEBUG(msg)   tinydb::Logger::Instance().Log(tinydb::LogLevel::DEBUG,   __FILE__, __LINE__, msg)
#define LOG_INFO(msg)    tinydb::Logger::Instance().Log(tinydb::LogLevel::INFO,    __FILE__, __LINE__, msg)
#define LOG_WARNING(msg) tinydb::Logger::Instance().Log(tinydb::LogLevel::WARNING, __FILE__, __LINE__, msg)
#define LOG_ERROR(msg)   tinydb::Logger::Instance().Log(tinydb::LogLevel::ERROR,   __FILE__, __LINE__, msg)
