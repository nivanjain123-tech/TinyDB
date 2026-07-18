# TinyDB

A lightweight, educational SQL Database Engine built completely from scratch in Modern C++17.

TinyDB is a production-quality, fully functional relational database engine designed to demonstrate the core components of modern RDBMS architecture. It implements its own storage engine, buffer pool manager, SQL parser, query planner, optimizer, and execution engine, avoiding any third-party database libraries like SQLite or RocksDB.

## 🏗️ Architecture Overview

TinyDB follows the classic architecture of a relational database system:

1. **Storage Engine & Page Layout (`src/storage`, `src/page`)**
   - Implements a slotted page architecture (similar to PostgreSQL and InnoDB).
   - Manages variable-length records dynamically.
   - Paging system handles fixed-size (4KB) blocks on disk.

2. **Buffer Pool Manager (`src/buffer`)**
   - In-memory cache over the disk manager.
   - Implements LRU (Least Recently Used) replacement policy.
   - Handles pinning/unpinning and dirty page flushing for persistence.

3. **Transaction Manager (`src/transaction`)**
   - Manages concurrent transactions and transaction state (Active, Committed, Aborted).
   - Prevents use-after-free bugs and ensures correct memory lifecycle.

4. **SQL Parser & AST (`src/lexer`, `src/parser`)**
   - Recursive descent parser built from scratch without Bison/Flex.
   - Supports `CREATE TABLE`, `DROP TABLE`, `INSERT`, `SELECT`, `UPDATE`, and `DELETE`.
   - Tokenizes and constructs an Abstract Syntax Tree (AST).

5. **Catalog & Metadata (`src/catalog`)**
   - Persists schema metadata to disk (Page 0).
   - Serializes table information (name, column definitions) dynamically.

6. **Query Planner & Optimizer (`src/planner`, `src/optimizer`)**
   - Translates AST into a logical plan of relational algebra nodes.
   - Applies optimization rules (e.g., predicate pushdown, index selection).

7. **Execution Engine (`src/executor`)**
   - Iterator (Volcano) model for query execution.
   - Supports sequential scans, filtering, aggregation, and projections.

## 🚀 Getting Started

### Prerequisites

- CMake 3.10+
- A modern C++17 compiler (GCC, Clang, or MSVC)
- Git

### Build Instructions

```bash
# Clone the repository
git clone https://github.com/yourusername/TinyDB.git
cd TinyDB

# Create a build directory
mkdir build && cd build

# Configure and compile
cmake ..
cmake --build .

# Run the TinyDB CLI
./src/tinydb
```

## 🛠️ Usage

TinyDB provides an interactive command-line interface (CLI).

```sql
tinydb> CREATE TABLE Student (id INT, name VARCHAR, cgpa DOUBLE);
Table 'Student' created.

tinydb> INSERT INTO Student VALUES (1, 'Nivan', 8.5);
1 row(s) inserted.

tinydb> INSERT INTO Student VALUES (2, 'Rahul', 9.1);
1 row(s) inserted.

tinydb> SELECT * FROM Student WHERE cgpa > 9.0;
+----+-------+------+
| id | name  | cgpa |
+----+-------+------+
| 2  | Rahul | 9.1  |
+----+-------+------+
1 row(s) returned.
```

To exit the CLI, press `Ctrl+D` or type `.exit`.

## 🧪 Testing and Benchmarks

TinyDB includes a comprehensive suite of unit tests, functional tests, and benchmarks. It is verified using AddressSanitizer (ASan) and UndefinedBehaviorSanitizer (UBSan).

```bash
# Run unit tests
./build/tinydb_test

# Run benchmarks
./build/tinydb_benchmark

# Run functional and persistence workflow tests
./run_functional_tests.sh
```

## 🧠 Engineering Standards

- **Memory Safety:** rigorously tested against Use-After-Free and Memory Leaks via Clang Sanitizers.
- **Persistence:** Catalog and data safely flush to disk to survive application restarts.
- **Clean Code:** Google C++ Style Guide compliant, decoupled component architecture, robust error handling.
- **Standard Library:** No third-party DB backends.

## 📜 License

This project is licensed under the MIT License - see the LICENSE file for details.
