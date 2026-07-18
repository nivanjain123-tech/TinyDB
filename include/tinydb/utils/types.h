#pragma once

#include <cstdint>
#include <string>
#include <variant>
#include <vector>
#include <optional>
#include <iostream>
#include <sstream>

namespace tinydb {

// ============================================================================
// Fundamental type aliases
// ============================================================================
// Using fixed-width types ensures consistent behavior across platforms.
// These aliases provide semantic meaning throughout the codebase —
// a page_id_t is immediately recognizable as a page identifier,
// not just "some uint32."

using page_id_t  = uint32_t;
using frame_id_t = uint32_t;
using txn_id_t   = uint32_t;
using slot_id_t  = uint16_t;
using lsn_t      = uint64_t;

// ============================================================================
// System constants
// ============================================================================
// Page size matches the OS virtual memory page size on most platforms (4 KB).
// This avoids partial page reads at the OS level and simplifies alignment.

static constexpr uint32_t PAGE_SIZE        = 4096;
static constexpr page_id_t INVALID_PAGE_ID = static_cast<page_id_t>(-1);
static constexpr txn_id_t INVALID_TXN_ID   = static_cast<txn_id_t>(-1);
static constexpr frame_id_t INVALID_FRAME_ID = static_cast<frame_id_t>(-1);
static constexpr lsn_t INVALID_LSN         = 0;
static constexpr uint32_t DEFAULT_POOL_SIZE = 1024;  // 1024 frames = 4 MB
static constexpr uint32_t MAX_VARCHAR_LEN   = 255;

// Magic number written to the meta page to identify TinyDB database files.
// Chosen to be easily recognizable in a hex dump: "TnDB" in ASCII.
static constexpr uint32_t TINYDB_MAGIC = 0x546E4442;
static constexpr uint32_t TINYDB_VERSION = 1;

// ============================================================================
// Data types supported by TinyDB
// ============================================================================
// These map directly to SQL types. The enum is used in the schema/catalog
// to describe column types and in the serializer to determine byte layout.

enum class DataType : uint8_t {
    INTEGER = 0,   // 64-bit signed integer
    DOUBLE  = 1,   // 64-bit IEEE 754 double
    BOOLEAN = 2,   // 1 byte (0 or 1)
    TEXT    = 3,   // Variable-length string (up to MAX_VARCHAR_LEN)
    VARCHAR = 4    // Variable-length string with explicit max length
};

/// Returns the human-readable name of a data type (for error messages and CLI output).
inline std::string DataTypeToString(DataType type) {
    switch (type) {
        case DataType::INTEGER: return "INTEGER";
        case DataType::DOUBLE:  return "DOUBLE";
        case DataType::BOOLEAN: return "BOOLEAN";
        case DataType::TEXT:    return "TEXT";
        case DataType::VARCHAR: return "VARCHAR";
    }
    return "UNKNOWN";
}

/// Parses a string into a DataType. Returns std::nullopt on failure.
inline std::optional<DataType> StringToDataType(const std::string& str) {
    if (str == "INT" || str == "INTEGER") return DataType::INTEGER;
    if (str == "DOUBLE" || str == "FLOAT")  return DataType::DOUBLE;
    if (str == "BOOLEAN" || str == "BOOL")  return DataType::BOOLEAN;
    if (str == "TEXT")    return DataType::TEXT;
    if (str == "VARCHAR") return DataType::VARCHAR;
    return std::nullopt;
}

/// Returns the fixed-size byte footprint for a data type.
/// Variable-length types (TEXT, VARCHAR) return 0 — their actual size
/// depends on the stored value and is encoded inline with a length prefix.
inline uint32_t GetFixedSize(DataType type) {
    switch (type) {
        case DataType::INTEGER: return sizeof(int64_t);   // 8 bytes
        case DataType::DOUBLE:  return sizeof(double);     // 8 bytes
        case DataType::BOOLEAN: return 1;                  // 1 byte
        case DataType::TEXT:    return 0;                   // variable
        case DataType::VARCHAR: return 0;                   // variable
    }
    return 0;
}

/// Returns true if the data type has a variable-length encoding.
inline bool IsVariableLength(DataType type) {
    return type == DataType::TEXT || type == DataType::VARCHAR;
}

// ============================================================================
// Value — the universal data carrier
// ============================================================================
// std::variant provides type-safe tagged unions without manual discriminators.
// std::monostate represents SQL NULL — a value that has no type.
// The order of types in the variant matches DataType enum values for clarity.

using Value = std::variant<std::monostate, int64_t, double, bool, std::string>;

/// Returns true if the value represents SQL NULL.
inline bool IsNull(const Value& val) {
    return std::holds_alternative<std::monostate>(val);
}

/// Converts a Value to a human-readable string for CLI output.
inline std::string ValueToString(const Value& val) {
    if (IsNull(val)) return "NULL";

    return std::visit([](const auto& v) -> std::string {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, std::monostate>) {
            return "NULL";
        } else if constexpr (std::is_same_v<T, int64_t>) {
            return std::to_string(v);
        } else if constexpr (std::is_same_v<T, double>) {
            std::ostringstream oss;
            oss << v;
            return oss.str();
        } else if constexpr (std::is_same_v<T, bool>) {
            return v ? "true" : "false";
        } else if constexpr (std::is_same_v<T, std::string>) {
            return v;
        }
    }, val);
}

// ============================================================================
// RecordID — uniquely identifies a record on disk
// ============================================================================
// A RecordID is the (page_id, slot_id) pair that indexes use to point
// back to the actual row data. This is stable across page compaction
// because the slot directory provides indirection.

struct RecordID {
    page_id_t page_id{INVALID_PAGE_ID};
    slot_id_t slot_id{0};

    bool operator==(const RecordID& other) const {
        return page_id == other.page_id && slot_id == other.slot_id;
    }

    bool operator!=(const RecordID& other) const {
        return !(*this == other);
    }

    bool IsValid() const {
        return page_id != INVALID_PAGE_ID;
    }
};

// Hash function for RecordID so it can be used as an unordered_map key.
struct RecordIDHash {
    std::size_t operator()(const RecordID& rid) const {
        // Combine page_id and slot_id using a common hash mixing technique.
        auto h1 = std::hash<page_id_t>{}(rid.page_id);
        auto h2 = std::hash<slot_id_t>{}(rid.slot_id);
        return h1 ^ (h2 << 16);
    }
};

// ============================================================================
// Page types
// ============================================================================
// Each page on disk is tagged with a type byte so the system can interpret
// its contents correctly during recovery or debugging.

enum class PageType : uint8_t {
    INVALID    = 0,
    META       = 1,   // Database metadata (page 0)
    TABLE_DATA = 2,   // Slotted page containing table records
    INDEX_INTERNAL = 3,  // B+ tree internal node
    INDEX_LEAF     = 4,  // B+ tree leaf node
    HASH_BUCKET    = 5,  // Hash index bucket
    FREE       = 6    // Deallocated page on the free list
};

// ============================================================================
// Aggregate function types
// ============================================================================

enum class AggFunc : uint8_t {
    COUNT = 0,
    MIN   = 1,
    MAX   = 2,
    AVG   = 3,
    SUM   = 4
};

inline std::string AggFuncToString(AggFunc func) {
    switch (func) {
        case AggFunc::COUNT: return "COUNT";
        case AggFunc::MIN:   return "MIN";
        case AggFunc::MAX:   return "MAX";
        case AggFunc::AVG:   return "AVG";
        case AggFunc::SUM:   return "SUM";
    }
    return "UNKNOWN";
}

}  // namespace tinydb
