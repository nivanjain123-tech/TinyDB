#include "tinydb/buffer/buffer_pool_manager.h"
#include "tinydb/catalog/catalog.h"
#include "tinydb/executor/executor.h"
#include "tinydb/parser/parser.h"
#include "tinydb/lexer/lexer.h"
#include "tinydb/planner/planner.h"
#include "tinydb/optimizer/optimizer.h"
#include "tinydb/storage/disk_manager.h"
#include "tinydb/utils/logger.h"
#include "tinydb/utils/types.h"

#include <chrono>
#include <iostream>
#include <memory>
#include <string>

using namespace tinydb;

ExecutionResult RunSQL(const std::string& sql, Catalog* catalog, BufferPoolManager* bpm) {
    Lexer lexer(sql);
    auto tokens = lexer.Tokenize();
    Parser parser(tokens);
    auto statements = parser.ParseAll();

    Planner planner(catalog);
    Optimizer optimizer(catalog);
    ExecutionContext ctx{catalog, bpm};
    Executor executor(ctx);

    ExecutionResult result;
    for (auto& stmt : statements) {
        auto plan = planner.CreatePlan(std::move(stmt));
        plan = optimizer.Optimize(std::move(plan));
        result = executor.Execute(plan.get());
    }
    return result;
}

int main() {
    Logger::Instance().SetLevel(LogLevel::WARNING);
    // Use an in-memory or throwaway DB for benchmarking
    system("rm -f benchmark.db");
    auto disk_manager = std::make_unique<DiskManager>("benchmark.db");
    auto bpm = std::make_unique<BufferPoolManager>(1024, disk_manager.get());
    auto catalog = std::make_unique<Catalog>(bpm.get());

    std::cout << "========================================\n";
    std::cout << "TinyDB Benchmarks\n";
    std::cout << "========================================\n";

    // 1. Create Table
    RunSQL("CREATE TABLE Bench(id INT, val DOUBLE);", catalog.get(), bpm.get());

    // 2. Insert 10,000 rows
    std::cout << "Inserting 10,000 rows...\n";
    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < 10000; ++i) {
        RunSQL("INSERT INTO Bench VALUES(" + std::to_string(i) + ", 3.14);", catalog.get(), bpm.get());
    }
    auto end = std::chrono::high_resolution_clock::now();
    std::cout << "Insert Time: " 
              << std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count() 
              << " ms\n";

    // 3. Sequential Scan
    std::cout << "Running Sequential Scan (SELECT * FROM Bench)...\n";
    start = std::chrono::high_resolution_clock::now();
    auto res = RunSQL("SELECT * FROM Bench;", catalog.get(), bpm.get());
    end = std::chrono::high_resolution_clock::now();
    std::cout << "Scan Time: " 
              << std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count() 
              << " ms (Rows: " << res.rows.size() << ")\n";

    // 4. Update
    std::cout << "Running Update (UPDATE Bench SET val=2.71 WHERE id=500)...\n";
    start = std::chrono::high_resolution_clock::now();
    RunSQL("UPDATE Bench SET val=2.71 WHERE id=500;", catalog.get(), bpm.get());
    end = std::chrono::high_resolution_clock::now();
    std::cout << "Update Time: " 
              << std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count() 
              << " ms\n";

    // 5. Delete
    std::cout << "Running Delete (DELETE FROM Bench WHERE id=9999)...\n";
    start = std::chrono::high_resolution_clock::now();
    RunSQL("DELETE FROM Bench WHERE id=9999;", catalog.get(), bpm.get());
    end = std::chrono::high_resolution_clock::now();
    std::cout << "Delete Time: " 
              << std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count() 
              << " ms\n";

    std::cout << "========================================\n";
    std::cout << "Benchmarks complete.\n";
    return 0;
}
