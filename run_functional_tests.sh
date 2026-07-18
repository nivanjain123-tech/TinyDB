#!/bin/bash
set -e

cd /Users/nivanvishaljain/Desktop/SWE/TinyDB/build

echo "======================================"
echo "Running Functional Workflow Test"
echo "======================================"
rm -f test_functional.db
./src/tinydb -d test_functional.db < ../test_workflow.sql

echo "======================================"
echo "Running Error Test"
echo "======================================"
rm -f test_error.db
./src/tinydb -d test_error.db < ../test_error.sql || true

echo "======================================"
echo "Running Persistence Test"
echo "======================================"
rm -f test_persist.db
echo "Step 1: Create and Insert"
./src/tinydb -d test_persist.db < ../test_persist_1.sql
echo "Step 2: Restart and Select (should return 2 rows)"
./src/tinydb -d test_persist.db < ../test_persist_2.sql

echo "======================================"
echo "All validation tests complete."
echo "======================================"
