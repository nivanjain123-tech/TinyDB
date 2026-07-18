#pragma once

#include "tinydb/utils/types.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace tinydb {

// ============================================================================
// Column — describes a single column in a table schema
// ============================================================================

struct Column {
    std::string name;
    DataType type;
    uint32_t max_length;  // For VARCHAR; 0 for fixed-size types

    Column() : type(DataType::INTEGER), max_length(0) {}

    Column(std::string n, DataType t, uint32_t max_len = 0)
        : name(std::move(n)), type(t), max_length(max_len) {}
};

// ============================================================================
// Schema — ordered collection of columns defining a table's structure
// ============================================================================
// The schema serves two roles:
//   1. Metadata: describes what columns a table has
//   2. Serialization guide: tells the Record class how to serialize/
//      deserialize each column based on its type and position
//
// An internal hash map provides O(1) column name → index lookup,
// which is critical for query execution (WHERE clauses, projections).

class Schema {
public:
    Schema() = default;
    explicit Schema(std::vector<Column> columns);

    const std::vector<Column>& GetColumns() const;
    size_t GetColumnCount() const;

    /// Returns the index of the column with the given name, or -1 if not found.
    int GetColumnIndex(const std::string& name) const;

    /// Returns the column at the given index. Throws if out of range.
    const Column& GetColumn(size_t index) const;

    /// Returns the number of bytes needed for the null bitmap.
    /// Each column takes 1 bit; rounded up to whole bytes.
    uint32_t GetNullBitmapSize() const;

private:
    std::vector<Column> columns_;
    std::unordered_map<std::string, size_t> name_index_;
};

// ============================================================================
// Record — a single row of data
// ============================================================================
// A Record stores values as a vector of Value variants. Serialization
// converts this to a compact binary format; deserialization reconstructs it.
//
// Binary format:
//   [null_bitmap: ceil(N/8) bytes]
//   [column_0 data]
//   [column_1 data]
//   ...
//   [column_N-1 data]
//
// Fixed-size columns (INT, DOUBLE, BOOL) are written inline.
// Variable-length columns (TEXT, VARCHAR) are prefixed with a 2-byte length.
//
// Design decision: We serialize columns in schema order (not grouped by
// fixed/variable). This simplifies the logic and makes it easy to skip
// columns during projection pushdown in the future.

class Record {
public:
    Record() = default;
    explicit Record(std::vector<Value> values);

    const Value& GetValue(size_t index) const;
    void SetValue(size_t index, const Value& value);
    size_t GetColumnCount() const;
    const std::vector<Value>& GetValues() const;

    /// Serializes the record into the destination buffer according to the schema.
    /// @return Number of bytes written
    static uint32_t Serialize(const Record& record, const Schema& schema,
                              char* dest);

    /// Deserializes a record from a byte buffer according to the schema.
    static Record Deserialize(const char* src, const Schema& schema);

    /// Computes the serialized size of a record without writing any data.
    /// Useful for checking if a record will fit on a page before inserting.
    static uint32_t ComputeSize(const Record& record, const Schema& schema);

private:
    std::vector<Value> values_;
};

}  // namespace tinydb
