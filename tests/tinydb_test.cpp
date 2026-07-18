// ============================================================================
// TinyDB — Comprehensive Test Suite
// ============================================================================
// Tests for all major components: Lexer, Parser, Page, Record, DiskManager,
// BufferPool, LRUReplacer, Catalog, Planner, Optimizer, ExpressionEvaluator,
// Executor, and end-to-end SQL pipeline.

#include "tinydb/buffer/buffer_pool_manager.h"
#include "tinydb/buffer/lru_replacer.h"
#include "tinydb/catalog/catalog.h"
#include "tinydb/executor/executor.h"
#include "tinydb/executor/expression_evaluator.h"
#include "tinydb/lexer/lexer.h"
#include "tinydb/optimizer/optimizer.h"
#include "tinydb/page/page.h"
#include "tinydb/parser/parser.h"
#include "tinydb/planner/planner.h"
#include "tinydb/storage/disk_manager.h"
#include "tinydb/storage/record.h"
#include "tinydb/storage/table_page.h"
#include "tinydb/transaction/log_manager.h"
#include "tinydb/transaction/transaction.h"
#include "tinydb/transaction/transaction_manager.h"
#include "tinydb/transaction/lock_manager.h"
#include "tinydb/utils/error.h"
#include "tinydb/utils/types.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

using namespace tinydb;

// ============================================================================
// Test Fixture — Creates and cleans up temporary database files
// ============================================================================

class TinyDBTest : public ::testing::Test {
protected:
    void SetUp() override {
        db_path_ = "test_db_" + std::to_string(counter_++) + ".db";
        log_path_ = "test_wal_" + std::to_string(counter_) + ".log";
    }

    void TearDown() override {
        std::remove(db_path_.c_str());
        std::remove(log_path_.c_str());
    }

    std::string db_path_;
    std::string log_path_;
    static int counter_;
};

int TinyDBTest::counter_ = 0;

// ============================================================================
// Phase 2: Lexer Tests
// ============================================================================

TEST_F(TinyDBTest, LexerTokenizesSelectStatement) {
    Lexer lexer("SELECT * FROM users WHERE age > 18;");
    auto tokens = lexer.Tokenize();

    ASSERT_GE(tokens.size(), 8u);
    EXPECT_EQ(tokens[0].type, TokenType::SELECT);
    EXPECT_EQ(tokens[1].type, TokenType::STAR);
    EXPECT_EQ(tokens[2].type, TokenType::FROM);
    EXPECT_EQ(tokens[3].type, TokenType::IDENTIFIER);
    EXPECT_EQ(tokens[3].value, "users");
    EXPECT_EQ(tokens[4].type, TokenType::WHERE);
}

TEST_F(TinyDBTest, LexerTokenizesCreateTable) {
    Lexer lexer("CREATE TABLE employees (id INT, name VARCHAR(100), salary DOUBLE);");
    auto tokens = lexer.Tokenize();

    EXPECT_EQ(tokens[0].type, TokenType::CREATE);
    EXPECT_EQ(tokens[1].type, TokenType::TABLE);
    EXPECT_EQ(tokens[2].type, TokenType::IDENTIFIER);
    EXPECT_EQ(tokens[2].value, "employees");
}

TEST_F(TinyDBTest, LexerHandlesStringLiterals) {
    Lexer lexer("INSERT INTO t VALUES ('hello world', 42);");
    auto tokens = lexer.Tokenize();

    bool found_string = false;
    for (const auto& t : tokens) {
        if (t.type == TokenType::STRING_LITERAL && t.value == "hello world") {
            found_string = true;
        }
    }
    EXPECT_TRUE(found_string);
}

TEST_F(TinyDBTest, LexerCaseInsensitive) {
    Lexer lexer("select FROM where");
    auto tokens = lexer.Tokenize();

    EXPECT_EQ(tokens[0].type, TokenType::SELECT);
    EXPECT_EQ(tokens[1].type, TokenType::FROM);
    EXPECT_EQ(tokens[2].type, TokenType::WHERE);
}

TEST_F(TinyDBTest, LexerTokenizesNumbers) {
    Lexer lexer("42 3.14 -7");
    auto tokens = lexer.Tokenize();

    EXPECT_EQ(tokens[0].type, TokenType::INTEGER_LITERAL);
    EXPECT_EQ(tokens[0].value, "42");
    EXPECT_EQ(tokens[1].type, TokenType::DOUBLE_LITERAL);
    EXPECT_EQ(tokens[1].value, "3.14");
}

// ============================================================================
// Phase 3: Parser Tests
// ============================================================================

TEST_F(TinyDBTest, ParserParsesCreateTable) {
    Lexer lexer("CREATE TABLE users (id INT, name TEXT);");
    auto tokens = lexer.Tokenize();
    Parser parser(tokens);
    auto stmt = parser.Parse();

    auto* create = dynamic_cast<CreateTableStatement*>(stmt.get());
    ASSERT_NE(create, nullptr);
    EXPECT_EQ(create->table_name, "users");
    EXPECT_EQ(create->columns.size(), 2u);
    EXPECT_EQ(create->columns[0].name, "id");
    EXPECT_EQ(create->columns[0].data_type, DataType::INTEGER);
    EXPECT_EQ(create->columns[1].name, "name");
    EXPECT_EQ(create->columns[1].data_type, DataType::TEXT);
}

TEST_F(TinyDBTest, ParserParsesInsert) {
    Lexer lexer("INSERT INTO users VALUES (1, 'Alice');");
    auto tokens = lexer.Tokenize();
    Parser parser(tokens);
    auto stmt = parser.Parse();

    auto* insert = dynamic_cast<InsertStatement*>(stmt.get());
    ASSERT_NE(insert, nullptr);
    EXPECT_EQ(insert->table_name, "users");
    EXPECT_EQ(insert->values.size(), 1u);
    EXPECT_EQ(insert->values[0].size(), 2u);
}

TEST_F(TinyDBTest, ParserParsesSelectWithWhereOrderLimit) {
    Lexer lexer("SELECT * FROM users WHERE age > 18 ORDER BY name ASC LIMIT 10;");
    auto tokens = lexer.Tokenize();
    Parser parser(tokens);
    auto stmt = parser.Parse();

    auto* select = dynamic_cast<SelectStatement*>(stmt.get());
    ASSERT_NE(select, nullptr);
    EXPECT_TRUE(select->select_all);
    EXPECT_EQ(select->from_table, "users");
    ASSERT_NE(select->where_clause, nullptr);
    EXPECT_EQ(select->order_by.size(), 1u);
    EXPECT_EQ(select->order_by[0].column_name, "name");
    EXPECT_TRUE(select->order_by[0].ascending);
    ASSERT_TRUE(select->limit.has_value());
    EXPECT_EQ(select->limit.value(), 10);
}

TEST_F(TinyDBTest, ParserParsesUpdate) {
    Lexer lexer("UPDATE users SET name = 'Bob' WHERE id = 1;");
    auto tokens = lexer.Tokenize();
    Parser parser(tokens);
    auto stmt = parser.Parse();

    auto* update = dynamic_cast<UpdateStatement*>(stmt.get());
    ASSERT_NE(update, nullptr);
    EXPECT_EQ(update->table_name, "users");
    EXPECT_EQ(update->assignments.size(), 1u);
    EXPECT_EQ(update->assignments[0].column_name, "name");
}

TEST_F(TinyDBTest, ParserParsesDelete) {
    Lexer lexer("DELETE FROM users WHERE id = 5;");
    auto tokens = lexer.Tokenize();
    Parser parser(tokens);
    auto stmt = parser.Parse();

    auto* del = dynamic_cast<DeleteStatement*>(stmt.get());
    ASSERT_NE(del, nullptr);
    EXPECT_EQ(del->table_name, "users");
    ASSERT_NE(del->where_clause, nullptr);
}

TEST_F(TinyDBTest, ParserParsesMultipleStatements) {
    Lexer lexer("CREATE TABLE t (x INT); INSERT INTO t VALUES (1);");
    auto tokens = lexer.Tokenize();
    Parser parser(tokens);
    auto stmts = parser.ParseAll();

    EXPECT_EQ(stmts.size(), 2u);
    EXPECT_NE(dynamic_cast<CreateTableStatement*>(stmts[0].get()), nullptr);
    EXPECT_NE(dynamic_cast<InsertStatement*>(stmts[1].get()), nullptr);
}

TEST_F(TinyDBTest, ParserParsesAggregates) {
    Lexer lexer("SELECT COUNT(*), MIN(age), MAX(age) FROM users;");
    auto tokens = lexer.Tokenize();
    Parser parser(tokens);
    auto stmt = parser.Parse();

    auto* select = dynamic_cast<SelectStatement*>(stmt.get());
    ASSERT_NE(select, nullptr);
    EXPECT_EQ(select->columns.size(), 3u);
}

// ============================================================================
// Phase 4: Page Tests
// ============================================================================

TEST_F(TinyDBTest, PageInsertAndRetrieveRecords) {
    Page page;
    page.Init(0);

    EXPECT_EQ(page.GetPageId(), 0u);
    EXPECT_EQ(page.GetNumRecords(), 0u);
    EXPECT_GT(page.GetFreeSpace(), 0u);

    // Insert a record
    const char data[] = "Hello, TinyDB!";
    slot_id_t slot = page.InsertRecord(data, sizeof(data));
    EXPECT_EQ(slot, 0);
    EXPECT_EQ(page.GetNumRecords(), 1u);

    // Retrieve the record
    uint16_t size;
    const char* retrieved = page.GetRecord(slot, &size);
    EXPECT_EQ(size, sizeof(data));
    EXPECT_EQ(std::string(retrieved, size), std::string(data, sizeof(data)));
}

TEST_F(TinyDBTest, PageDeleteAndSlotReuse) {
    Page page;
    page.Init(0);

    const char data1[] = "Record 1";
    const char data2[] = "Record 2";
    const char data3[] = "Record 3";

    slot_id_t s1 = page.InsertRecord(data1, sizeof(data1));
    page.InsertRecord(data2, sizeof(data2));

    // Delete first record
    page.DeleteRecord(s1);
    EXPECT_TRUE(page.IsSlotEmpty(s1));

    // New insert should reuse the deleted slot
    slot_id_t s3 = page.InsertRecord(data3, sizeof(data3));
    EXPECT_EQ(s3, s1);  // Reused slot 0
}

TEST_F(TinyDBTest, PageUpdateInPlace) {
    Page page;
    page.Init(0);

    const char data[] = "Original";
    slot_id_t slot = page.InsertRecord(data, sizeof(data));

    const char update[] = "Updated";
    bool ok = page.UpdateRecord(slot, update, sizeof(update));
    EXPECT_TRUE(ok);

    uint16_t size;
    const char* retrieved = page.GetRecord(slot, &size);
    EXPECT_EQ(std::string(retrieved, size), std::string(update, sizeof(update)));
}

TEST_F(TinyDBTest, PageFillsUp) {
    Page page;
    page.Init(0);

    // Fill the page until it's full
    char big_record[200];
    std::memset(big_record, 'X', sizeof(big_record));

    int count = 0;
    while (page.GetFreeSpace() >= sizeof(big_record) + Page::SLOT_SIZE) {
        page.InsertRecord(big_record, sizeof(big_record));
        count++;
    }

    EXPECT_GT(count, 0);
    EXPECT_THROW(page.InsertRecord(big_record, sizeof(big_record)), StorageException);
}

// ============================================================================
// Phase 4: Record Serialization Tests
// ============================================================================

TEST_F(TinyDBTest, RecordSerializeDeserialize) {
    std::vector<Column> cols = {
        {"id", DataType::INTEGER},
        {"name", DataType::TEXT},
        {"score", DataType::DOUBLE},
        {"active", DataType::BOOLEAN}
    };
    Schema schema(cols);

    std::vector<Value> values = {
        Value{int64_t(42)}, Value{std::string("Alice")},
        Value{3.14}, Value{true}
    };
    Record record(values);

    // Serialize
    uint32_t size = Record::ComputeSize(record, schema);
    std::vector<char> buffer(size);
    uint32_t written = Record::Serialize(record, schema, buffer.data());
    EXPECT_EQ(written, size);

    // Deserialize
    Record restored = Record::Deserialize(buffer.data(), schema);
    EXPECT_EQ(std::get<int64_t>(restored.GetValue(0)), 42);
    EXPECT_EQ(std::get<std::string>(restored.GetValue(1)), "Alice");
    EXPECT_DOUBLE_EQ(std::get<double>(restored.GetValue(2)), 3.14);
    EXPECT_EQ(std::get<bool>(restored.GetValue(3)), true);
}

TEST_F(TinyDBTest, RecordSerializeWithNulls) {
    std::vector<Column> cols = {
        {"id", DataType::INTEGER},
        {"name", DataType::TEXT}
    };
    Schema schema(cols);

    std::vector<Value> values = {Value{int64_t(1)}, Value{std::monostate{}}};
    Record record(values);

    uint32_t size = Record::ComputeSize(record, schema);
    std::vector<char> buffer(size);
    Record::Serialize(record, schema, buffer.data());

    Record restored = Record::Deserialize(buffer.data(), schema);
    EXPECT_EQ(std::get<int64_t>(restored.GetValue(0)), 1);
    EXPECT_TRUE(IsNull(restored.GetValue(1)));
}

// ============================================================================
// Phase 4: DiskManager Tests
// ============================================================================

TEST_F(TinyDBTest, DiskManagerAllocateAndReadWritePage) {
    DiskManager dm(db_path_);

    page_id_t pid = dm.AllocatePage();
    EXPECT_EQ(pid, 0u);

    // Write data
    char write_buf[PAGE_SIZE];
    std::memset(write_buf, 0, PAGE_SIZE);
    std::string msg = "DiskManager test";
    std::memcpy(write_buf, msg.c_str(), msg.size());
    dm.WritePage(pid, write_buf);

    // Read it back
    char read_buf[PAGE_SIZE];
    dm.ReadPage(pid, read_buf);
    EXPECT_EQ(std::string(read_buf, msg.size()), msg);
}

TEST_F(TinyDBTest, DiskManagerFreePageReuse) {
    DiskManager dm(db_path_);

    page_id_t p0 = dm.AllocatePage();
    page_id_t p1 = dm.AllocatePage();
    EXPECT_EQ(p0, 0u);
    EXPECT_EQ(p1, 1u);

    dm.DeallocatePage(p0);

    // Next allocation should reuse p0
    page_id_t p2 = dm.AllocatePage();
    EXPECT_EQ(p2, p0);
}

// ============================================================================
// Phase 5: LRU Replacer Tests
// ============================================================================

TEST_F(TinyDBTest, LRUReplacerEvictsLRU) {
    LRUReplacer replacer(3);

    replacer.Unpin(0);
    replacer.Unpin(1);
    replacer.Unpin(2);
    EXPECT_EQ(replacer.Size(), 3u);

    frame_id_t victim;
    EXPECT_TRUE(replacer.Victim(&victim));
    EXPECT_EQ(victim, 0u);  // LRU is frame 0

    EXPECT_TRUE(replacer.Victim(&victim));
    EXPECT_EQ(victim, 1u);

    EXPECT_EQ(replacer.Size(), 1u);
}

TEST_F(TinyDBTest, LRUReplacerPinRemovesFromCandidates) {
    LRUReplacer replacer(3);

    replacer.Unpin(0);
    replacer.Unpin(1);
    replacer.Pin(0);  // Remove frame 0

    frame_id_t victim;
    EXPECT_TRUE(replacer.Victim(&victim));
    EXPECT_EQ(victim, 1u);  // Frame 0 was pinned, so 1 is evicted

    EXPECT_FALSE(replacer.Victim(&victim));  // Nothing left
}

// ============================================================================
// Phase 5: BufferPool Tests
// ============================================================================

TEST_F(TinyDBTest, BufferPoolFetchAndUnpin) {
    DiskManager dm(db_path_);
    BufferPoolManager bpm(4, &dm);

    page_id_t pid;
    Page* page = bpm.NewPage(&pid);
    ASSERT_NE(page, nullptr);
    EXPECT_EQ(pid, 0u);

    // Write data to the page
    page->Init(pid);
    const char data[] = "BufferPool test";
    page->InsertRecord(data, sizeof(data));

    bpm.UnpinPage(pid, true);

    // Fetch it back
    Page* fetched = bpm.FetchPage(pid);
    ASSERT_NE(fetched, nullptr);
    EXPECT_EQ(fetched->GetPageId(), pid);
    EXPECT_EQ(fetched->GetNumRecords(), 1u);
    bpm.UnpinPage(pid, false);
}

TEST_F(TinyDBTest, BufferPoolEviction) {
    DiskManager dm(db_path_);
    BufferPoolManager bpm(2, &dm);  // Very small pool

    page_id_t p0, p1, p2;
    Page* page0 = bpm.NewPage(&p0);
    Page* page1 = bpm.NewPage(&p1);
    ASSERT_NE(page0, nullptr);
    ASSERT_NE(page1, nullptr);

    bpm.UnpinPage(p0, true);
    bpm.UnpinPage(p1, true);

    // Allocating a 3rd page should evict p0 (LRU)
    Page* page2 = bpm.NewPage(&p2);
    ASSERT_NE(page2, nullptr);
    bpm.UnpinPage(p2, true);

    // p0 should have been evicted but can be fetched back from disk
    Page* re_fetched = bpm.FetchPage(p0);
    ASSERT_NE(re_fetched, nullptr);
    bpm.UnpinPage(p0, false);
}

TEST_F(TinyDBTest, BufferPoolCacheHitRatio) {
    DiskManager dm(db_path_);
    BufferPoolManager bpm(4, &dm);

    page_id_t pid;
    bpm.NewPage(&pid);
    bpm.UnpinPage(pid, false);

    // First fetch: miss
    bpm.FetchPage(pid);
    bpm.UnpinPage(pid, false);

    // Second fetch: hit (already in pool)
    bpm.FetchPage(pid);
    bpm.UnpinPage(pid, false);

    EXPECT_GE(bpm.GetHitCount(), 1u);
    EXPECT_GT(bpm.GetHitRatio(), 0.0);
}

// ============================================================================
// Phase 6: Catalog Tests
// ============================================================================

TEST_F(TinyDBTest, CatalogCreateAndGetTable) {
    DiskManager dm(db_path_);
    BufferPoolManager bpm(16, &dm);
    Catalog catalog(&bpm);

    std::vector<Column> cols = {{"id", DataType::INTEGER}, {"name", DataType::TEXT}};
    Schema schema(cols);

    catalog.CreateTable("users", schema);
    EXPECT_TRUE(catalog.TableExists("users"));

    TableInfo* info = catalog.GetTable("users");
    ASSERT_NE(info, nullptr);
    EXPECT_EQ(info->name, "users");
    EXPECT_EQ(info->schema.GetColumnCount(), 2u);
}

TEST_F(TinyDBTest, CatalogDropTable) {
    DiskManager dm(db_path_);
    BufferPoolManager bpm(16, &dm);
    Catalog catalog(&bpm);

    std::vector<Column> cols = {{"x", DataType::INTEGER}};
    catalog.CreateTable("temp", Schema(cols));
    EXPECT_TRUE(catalog.TableExists("temp"));

    catalog.DropTable("temp");
    EXPECT_FALSE(catalog.TableExists("temp"));
}

TEST_F(TinyDBTest, CatalogDuplicateTableThrows) {
    DiskManager dm(db_path_);
    BufferPoolManager bpm(16, &dm);
    Catalog catalog(&bpm);

    std::vector<Column> cols = {{"x", DataType::INTEGER}};
    catalog.CreateTable("t", Schema(cols));

    EXPECT_THROW(catalog.CreateTable("t", Schema(cols)), CatalogException);
}

// ============================================================================
// Phase 8: ExpressionEvaluator Tests
// ============================================================================

TEST_F(TinyDBTest, EvaluatorLiteralAndColumn) {
    std::vector<Column> cols = {{"x", DataType::INTEGER}, {"y", DataType::DOUBLE}};
    Schema schema(cols);
    Record row({Value{int64_t(10)}, Value{2.5}});

    // Literal
    LiteralExpression lit(Value{int64_t(42)});
    Value v = ExpressionEvaluator::Evaluate(lit, row, schema);
    EXPECT_EQ(std::get<int64_t>(v), 42);

    // Column reference
    ColumnExpression col("x");
    v = ExpressionEvaluator::Evaluate(col, row, schema);
    EXPECT_EQ(std::get<int64_t>(v), 10);
}

TEST_F(TinyDBTest, EvaluatorComparison) {
    std::vector<Column> cols = {{"age", DataType::INTEGER}};
    Schema schema(cols);
    Record row({Value{int64_t(25)}});

    auto left = std::make_unique<ColumnExpression>("age");
    auto right = std::make_unique<LiteralExpression>(Value{int64_t(18)});
    BinaryExpression expr(std::move(left), ">", std::move(right));

    Value result = ExpressionEvaluator::Evaluate(expr, row, schema);
    EXPECT_TRUE(std::get<bool>(result));
}

TEST_F(TinyDBTest, EvaluatorLogicalOperators) {
    std::vector<Column> cols = {{"a", DataType::BOOLEAN}, {"b", DataType::BOOLEAN}};
    Schema schema(cols);
    Record row({Value{true}, Value{false}});

    auto l = std::make_unique<ColumnExpression>("a");
    auto r = std::make_unique<ColumnExpression>("b");
    BinaryExpression and_expr(std::move(l), "AND", std::move(r));

    Value result = ExpressionEvaluator::Evaluate(and_expr, row, schema);
    EXPECT_FALSE(std::get<bool>(result));
}

TEST_F(TinyDBTest, EvaluatorArithmetic) {
    std::vector<Column> cols = {{"x", DataType::INTEGER}};
    Schema schema(cols);
    Record row({Value{int64_t(10)}});

    auto left = std::make_unique<ColumnExpression>("x");
    auto right = std::make_unique<LiteralExpression>(Value{int64_t(5)});
    BinaryExpression expr(std::move(left), "+", std::move(right));

    Value result = ExpressionEvaluator::Evaluate(expr, row, schema);
    EXPECT_EQ(std::get<int64_t>(result), 15);
}

TEST_F(TinyDBTest, CompareValuesIntVsDouble) {
    EXPECT_EQ(ExpressionEvaluator::CompareValues(Value{int64_t(5)}, Value{5.0}), 0);
    EXPECT_LT(ExpressionEvaluator::CompareValues(Value{int64_t(3)}, Value{5.0}), 0);
    EXPECT_GT(ExpressionEvaluator::CompareValues(Value{10.0}, Value{int64_t(3)}), 0);
}

// ============================================================================
// Phase 10: Transaction Tests
// ============================================================================

TEST_F(TinyDBTest, TransactionWriteSet) {
    Transaction txn(0);
    EXPECT_EQ(txn.GetTxnId(), 0u);
    EXPECT_EQ(txn.GetState(), TransactionState::GROWING);

    WriteRecord wr;
    wr.type = WriteRecord::Type::INSERT;
    wr.page_id = 5;
    wr.slot_id = 3;
    txn.AddWriteRecord(std::move(wr));

    EXPECT_EQ(txn.GetWriteRecords().size(), 1u);
}

TEST_F(TinyDBTest, LogManagerAppendAndFlush) {
    LogManager lm(log_path_);

    LogRecord rec;
    rec.txn_id = 0;
    rec.type = LogRecordType::BEGIN;
    rec.page_id = INVALID_PAGE_ID;
    rec.slot_id = 0;

    lsn_t lsn = lm.AppendLog(rec);
    EXPECT_EQ(lsn, 1u);

    lsn = lm.AppendLog(rec);
    EXPECT_EQ(lsn, 2u);

    lm.Flush();
    EXPECT_EQ(lm.GetCurrentLSN(), 3u);
}

TEST_F(TinyDBTest, TransactionManagerBeginAndCommit) {
    LogManager lm(log_path_);
    LockManager lock_mgr;
    TransactionManager tm(&lm, &lock_mgr);

    Transaction* txn = tm.Begin();
    ASSERT_NE(txn, nullptr);
    EXPECT_EQ(txn->GetState(), TransactionState::GROWING);

    tm.Commit(txn);
    // After commit, the txn pointer may be invalidated (removed from map)
}

// ============================================================================
// End-to-End SQL Pipeline Tests
// ============================================================================

class E2ETest : public TinyDBTest {
protected:
    void SetUp() override {
        TinyDBTest::SetUp();
        dm_ = std::make_unique<DiskManager>(db_path_);
        bpm_ = std::make_unique<BufferPoolManager>(64, dm_.get());
        catalog_ = std::make_unique<Catalog>(bpm_.get());
        ctx_ = {catalog_.get(), bpm_.get()};
    }

    ExecutionResult RunSQL(const std::string& sql) {
        Lexer lexer(sql);
        auto tokens = lexer.Tokenize();
        Parser parser(tokens);
        auto stmt = parser.Parse();
        Planner planner(catalog_.get());
        Optimizer optimizer(catalog_.get());
        auto plan = planner.CreatePlan(std::move(stmt));
        plan = optimizer.Optimize(std::move(plan));
        Executor executor(ctx_);
        return executor.Execute(plan.get());
    }

    std::unique_ptr<DiskManager> dm_;
    std::unique_ptr<BufferPoolManager> bpm_;
    std::unique_ptr<Catalog> catalog_;
    ExecutionContext ctx_;
};

TEST_F(E2ETest, CreateTableAndInsert) {
    auto r = RunSQL("CREATE TABLE users (id INT, name TEXT, age INT);");
    EXPECT_FALSE(r.is_query);
    EXPECT_TRUE(r.message.find("created") != std::string::npos);

    r = RunSQL("INSERT INTO users VALUES (1, 'Alice', 30);");
    EXPECT_FALSE(r.is_query);
    EXPECT_TRUE(r.message.find("1 row") != std::string::npos);
}

TEST_F(E2ETest, InsertAndSelectAll) {
    RunSQL("CREATE TABLE t (x INT, y TEXT);");
    RunSQL("INSERT INTO t VALUES (1, 'a');");
    RunSQL("INSERT INTO t VALUES (2, 'b');");
    RunSQL("INSERT INTO t VALUES (3, 'c');");

    auto r = RunSQL("SELECT * FROM t;");
    EXPECT_TRUE(r.is_query);
    EXPECT_EQ(r.rows.size(), 3u);
}

TEST_F(E2ETest, SelectWithWhere) {
    RunSQL("CREATE TABLE nums (val INT);");
    RunSQL("INSERT INTO nums VALUES (10);");
    RunSQL("INSERT INTO nums VALUES (20);");
    RunSQL("INSERT INTO nums VALUES (30);");
    RunSQL("INSERT INTO nums VALUES (40);");

    auto r = RunSQL("SELECT * FROM nums WHERE val > 20;");
    EXPECT_EQ(r.rows.size(), 2u);
    // Both rows should have val > 20
    for (const auto& row : r.rows) {
        int64_t val = std::get<int64_t>(row.GetValue(0));
        EXPECT_GT(val, 20);
    }
}

TEST_F(E2ETest, SelectWithOrderBy) {
    RunSQL("CREATE TABLE scores (name TEXT, score INT);");
    RunSQL("INSERT INTO scores VALUES ('Charlie', 75);");
    RunSQL("INSERT INTO scores VALUES ('Alice', 95);");
    RunSQL("INSERT INTO scores VALUES ('Bob', 85);");

    auto r = RunSQL("SELECT * FROM scores ORDER BY score DESC;");
    EXPECT_EQ(r.rows.size(), 3u);
    EXPECT_EQ(std::get<int64_t>(r.rows[0].GetValue(1)), 95);  // Alice
    EXPECT_EQ(std::get<int64_t>(r.rows[1].GetValue(1)), 85);  // Bob
    EXPECT_EQ(std::get<int64_t>(r.rows[2].GetValue(1)), 75);  // Charlie
}

TEST_F(E2ETest, SelectWithLimit) {
    RunSQL("CREATE TABLE items (id INT);");
    for (int i = 1; i <= 10; ++i) {
        RunSQL("INSERT INTO items VALUES (" + std::to_string(i) + ");");
    }

    auto r = RunSQL("SELECT * FROM items LIMIT 3;");
    EXPECT_EQ(r.rows.size(), 3u);
}

TEST_F(E2ETest, UpdateRows) {
    RunSQL("CREATE TABLE emp (id INT, salary INT);");
    RunSQL("INSERT INTO emp VALUES (1, 50000);");
    RunSQL("INSERT INTO emp VALUES (2, 60000);");

    auto r = RunSQL("UPDATE emp SET salary = 70000 WHERE id = 1;");
    EXPECT_TRUE(r.message.find("1 row") != std::string::npos);

    r = RunSQL("SELECT * FROM emp WHERE id = 1;");
    EXPECT_EQ(r.rows.size(), 1u);
    EXPECT_EQ(std::get<int64_t>(r.rows[0].GetValue(1)), 70000);
}

TEST_F(E2ETest, DeleteRows) {
    RunSQL("CREATE TABLE t (x INT);");
    RunSQL("INSERT INTO t VALUES (1);");
    RunSQL("INSERT INTO t VALUES (2);");
    RunSQL("INSERT INTO t VALUES (3);");

    auto r = RunSQL("DELETE FROM t WHERE x = 2;");
    EXPECT_TRUE(r.message.find("1 row") != std::string::npos);

    r = RunSQL("SELECT * FROM t;");
    EXPECT_EQ(r.rows.size(), 2u);
}

TEST_F(E2ETest, DropTable) {
    RunSQL("CREATE TABLE temp (x INT);");
    EXPECT_TRUE(catalog_->TableExists("temp"));

    auto r = RunSQL("DROP TABLE temp;");
    EXPECT_FALSE(catalog_->TableExists("temp"));
}

TEST_F(E2ETest, MultipleDataTypes) {
    RunSQL("CREATE TABLE mixed (i INT, d DOUBLE, b BOOLEAN, t TEXT, v VARCHAR(50));");
    RunSQL("INSERT INTO mixed VALUES (42, 3.14, true, 'hello', 'world');");

    auto r = RunSQL("SELECT * FROM mixed;");
    EXPECT_EQ(r.rows.size(), 1u);
    EXPECT_EQ(std::get<int64_t>(r.rows[0].GetValue(0)), 42);
    EXPECT_DOUBLE_EQ(std::get<double>(r.rows[0].GetValue(1)), 3.14);
    EXPECT_EQ(std::get<bool>(r.rows[0].GetValue(2)), true);
    EXPECT_EQ(std::get<std::string>(r.rows[0].GetValue(3)), "hello");
    EXPECT_EQ(std::get<std::string>(r.rows[0].GetValue(4)), "world");
}

TEST_F(E2ETest, BatchInsert) {
    RunSQL("CREATE TABLE batch (id INT, name TEXT);");
    RunSQL("INSERT INTO batch VALUES (1, 'a'), (2, 'b'), (3, 'c');");

    auto r = RunSQL("SELECT * FROM batch;");
    EXPECT_EQ(r.rows.size(), 3u);
}

TEST_F(E2ETest, NullHandling) {
    RunSQL("CREATE TABLE nulltest (id INT, val TEXT);");
    RunSQL("INSERT INTO nulltest VALUES (1, NULL);");

    auto r = RunSQL("SELECT * FROM nulltest;");
    EXPECT_EQ(r.rows.size(), 1u);
    EXPECT_TRUE(IsNull(r.rows[0].GetValue(1)));
}

TEST_F(E2ETest, LargeTableScan) {
    RunSQL("CREATE TABLE big (id INT, data TEXT);");

    // Insert 100 rows
    for (int i = 0; i < 100; ++i) {
        RunSQL("INSERT INTO big VALUES (" + std::to_string(i) +
               ", 'row_" + std::to_string(i) + "');");
    }

    auto r = RunSQL("SELECT * FROM big;");
    EXPECT_EQ(r.rows.size(), 100u);

    // Verify ORDER BY works on large set
    r = RunSQL("SELECT * FROM big ORDER BY id DESC LIMIT 5;");
    EXPECT_EQ(r.rows.size(), 5u);
    EXPECT_EQ(std::get<int64_t>(r.rows[0].GetValue(0)), 99);
}

TEST_F(E2ETest, WhereWithAndOr) {
    RunSQL("CREATE TABLE people (name TEXT, age INT, active BOOLEAN);");
    RunSQL("INSERT INTO people VALUES ('Alice', 30, true);");
    RunSQL("INSERT INTO people VALUES ('Bob', 17, true);");
    RunSQL("INSERT INTO people VALUES ('Charlie', 25, false);");

    auto r = RunSQL("SELECT * FROM people WHERE age > 18 AND active = true;");
    EXPECT_EQ(r.rows.size(), 1u);
    EXPECT_EQ(std::get<std::string>(r.rows[0].GetValue(0)), "Alice");
}

TEST_F(E2ETest, CreateIndex) {
    RunSQL("CREATE TABLE indexed (id INT, val TEXT);");
    auto r = RunSQL("CREATE INDEX idx_id ON indexed (id);");
    EXPECT_TRUE(r.message.find("Index") != std::string::npos);
    EXPECT_TRUE(catalog_->IndexExists("idx_id"));
}

// ============================================================================
// Schema Tests
// ============================================================================

TEST_F(TinyDBTest, SchemaColumnLookup) {
    std::vector<Column> cols = {
        {"id", DataType::INTEGER}, {"name", DataType::TEXT},
        {"score", DataType::DOUBLE}
    };
    Schema schema(cols);

    EXPECT_EQ(schema.GetColumnCount(), 3u);
    EXPECT_EQ(schema.GetColumnIndex("id"), 0);
    EXPECT_EQ(schema.GetColumnIndex("name"), 1);
    EXPECT_EQ(schema.GetColumnIndex("score"), 2);
    EXPECT_EQ(schema.GetColumnIndex("nonexistent"), -1);
}

// ============================================================================
// TablePage Integration Tests
// ============================================================================

TEST_F(TinyDBTest, TablePageInsertAndRetrieve) {
    Page page;
    page.Init(0);
    TablePage tp(&page);

    std::vector<Column> cols = {{"id", DataType::INTEGER}, {"name", DataType::TEXT}};
    Schema schema(cols);

    Record rec({Value{int64_t(1)}, Value{std::string("Test")}});
    RecordID rid;
    bool ok = tp.InsertRecord(rec, schema, &rid);
    EXPECT_TRUE(ok);
    EXPECT_EQ(rid.page_id, 0u);

    Record retrieved = tp.GetRecord(rid.slot_id, schema);
    EXPECT_EQ(std::get<int64_t>(retrieved.GetValue(0)), 1);
    EXPECT_EQ(std::get<std::string>(retrieved.GetValue(1)), "Test");
}
