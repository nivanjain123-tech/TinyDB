#include "tinydb/storage/record.h"
#include "tinydb/utils/error.h"

#include <cstring>
#include <stdexcept>

namespace tinydb {

// ============================================================================
// Schema Implementation
// ============================================================================

Schema::Schema(std::vector<Column> columns) : columns_(std::move(columns)) {
    // Build the name → index map for O(1) lookup
    for (size_t i = 0; i < columns_.size(); ++i) {
        name_index_[columns_[i].name] = i;
    }
}

const std::vector<Column>& Schema::GetColumns() const { return columns_; }
size_t Schema::GetColumnCount() const { return columns_.size(); }

int Schema::GetColumnIndex(const std::string& name) const {
    auto it = name_index_.find(name);
    if (it == name_index_.end()) return -1;
    return static_cast<int>(it->second);
}

const Column& Schema::GetColumn(size_t index) const {
    if (index >= columns_.size()) {
        throw StorageException("Column index " + std::to_string(index) +
                               " out of range (schema has " +
                               std::to_string(columns_.size()) + " columns)");
    }
    return columns_[index];
}

uint32_t Schema::GetNullBitmapSize() const {
    // Each column needs 1 bit; round up to whole bytes
    return static_cast<uint32_t>((columns_.size() + 7) / 8);
}

// ============================================================================
// Record Implementation
// ============================================================================

Record::Record(std::vector<Value> values) : values_(std::move(values)) {}

const Value& Record::GetValue(size_t index) const {
    if (index >= values_.size()) {
        throw StorageException("Value index " + std::to_string(index) +
                               " out of range");
    }
    return values_[index];
}

void Record::SetValue(size_t index, const Value& value) {
    if (index >= values_.size()) {
        throw StorageException("Value index " + std::to_string(index) +
                               " out of range");
    }
    values_[index] = value;
}

size_t Record::GetColumnCount() const { return values_.size(); }
const std::vector<Value>& Record::GetValues() const { return values_; }

// ============================================================================
// Serialization
// ============================================================================
// Binary layout per record:
//   [null_bitmap: ceil(N/8) bytes]  — bit i set means column i is NULL
//   [col_0 data]                    — skipped if NULL
//   [col_1 data]
//   ...
//
// Fixed-size types are written directly (memcpy):
//   INTEGER: 8 bytes (int64_t)
//   DOUBLE:  8 bytes (double)
//   BOOLEAN: 1 byte (uint8_t, 0 or 1)
//
// Variable-length types are prefixed with a 2-byte length:
//   TEXT/VARCHAR: [uint16_t length][char data[length]]

uint32_t Record::Serialize(const Record& record, const Schema& schema,
                           char* dest) {
    size_t num_cols = schema.GetColumnCount();
    uint32_t bitmap_size = schema.GetNullBitmapSize();
    uint32_t offset = 0;

    // ── Write null bitmap ────────────────────────────────────────────────
    // Zero-initialize the bitmap, then set bits for NULL values
    std::memset(dest, 0, bitmap_size);
    for (size_t i = 0; i < num_cols; ++i) {
        if (IsNull(record.GetValue(i))) {
            // Set bit i: byte = i/8, bit position = i%8
            dest[i / 8] |= static_cast<char>(1 << (i % 8));
        }
    }
    offset = bitmap_size;

    // ── Write column data ────────────────────────────────────────────────
    for (size_t i = 0; i < num_cols; ++i) {
        const Value& val = record.GetValue(i);

        // Skip NULL columns — the bitmap already records them
        if (IsNull(val)) continue;

        const Column& col = schema.GetColumn(i);

        switch (col.type) {
            case DataType::INTEGER: {
                int64_t v = std::get<int64_t>(val);
                std::memcpy(dest + offset, &v, sizeof(v));
                offset += sizeof(v);
                break;
            }
            case DataType::DOUBLE: {
                double v = std::get<double>(val);
                std::memcpy(dest + offset, &v, sizeof(v));
                offset += sizeof(v);
                break;
            }
            case DataType::BOOLEAN: {
                uint8_t v = std::get<bool>(val) ? 1 : 0;
                std::memcpy(dest + offset, &v, sizeof(v));
                offset += sizeof(v);
                break;
            }
            case DataType::TEXT:
            case DataType::VARCHAR: {
                const std::string& s = std::get<std::string>(val);
                uint16_t len = static_cast<uint16_t>(s.size());
                std::memcpy(dest + offset, &len, sizeof(len));
                offset += sizeof(len);
                if (len > 0) {
                    std::memcpy(dest + offset, s.data(), len);
                    offset += len;
                }
                break;
            }
        }
    }

    return offset;
}

// ============================================================================
// Deserialization
// ============================================================================

Record Record::Deserialize(const char* src, const Schema& schema) {
    size_t num_cols = schema.GetColumnCount();
    uint32_t bitmap_size = schema.GetNullBitmapSize();
    uint32_t offset = bitmap_size;

    std::vector<Value> values;
    values.reserve(num_cols);

    for (size_t i = 0; i < num_cols; ++i) {
        // Check null bitmap
        bool is_null = (src[i / 8] >> (i % 8)) & 1;
        if (is_null) {
            values.emplace_back(std::monostate{});
            continue;
        }

        const Column& col = schema.GetColumn(i);

        switch (col.type) {
            case DataType::INTEGER: {
                int64_t v;
                std::memcpy(&v, src + offset, sizeof(v));
                offset += sizeof(v);
                values.emplace_back(v);
                break;
            }
            case DataType::DOUBLE: {
                double v;
                std::memcpy(&v, src + offset, sizeof(v));
                offset += sizeof(v);
                values.emplace_back(v);
                break;
            }
            case DataType::BOOLEAN: {
                uint8_t v;
                std::memcpy(&v, src + offset, sizeof(v));
                offset += sizeof(v);
                values.emplace_back(static_cast<bool>(v));
                break;
            }
            case DataType::TEXT:
            case DataType::VARCHAR: {
                uint16_t len;
                std::memcpy(&len, src + offset, sizeof(len));
                offset += sizeof(len);
                std::string s(src + offset, len);
                offset += len;
                values.emplace_back(std::move(s));
                break;
            }
        }
    }

    return Record(std::move(values));
}

// ============================================================================
// Size Computation
// ============================================================================

uint32_t Record::ComputeSize(const Record& record, const Schema& schema) {
    size_t num_cols = schema.GetColumnCount();
    uint32_t size = schema.GetNullBitmapSize();

    for (size_t i = 0; i < num_cols; ++i) {
        const Value& val = record.GetValue(i);
        if (IsNull(val)) continue;

        const Column& col = schema.GetColumn(i);

        switch (col.type) {
            case DataType::INTEGER: size += sizeof(int64_t); break;
            case DataType::DOUBLE:  size += sizeof(double); break;
            case DataType::BOOLEAN: size += 1; break;
            case DataType::TEXT:
            case DataType::VARCHAR: {
                const std::string& s = std::get<std::string>(val);
                size += sizeof(uint16_t) + static_cast<uint32_t>(s.size());
                break;
            }
        }
    }

    return size;
}

}  // namespace tinydb
