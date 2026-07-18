CREATE TABLE Employees (id INT, name TEXT, salary DOUBLE);

INSERT INTO Employees VALUES (1, "Alice", 95000.0);
INSERT INTO Employees VALUES (2, "Bob", 82000.0);
INSERT INTO Employees VALUES (3, "Charlie", 105000.0);
INSERT INTO Employees VALUES (4, "David", 78000.0);

SELECT * FROM Employees;

SELECT * FROM Employees WHERE salary > 90000.0;

UPDATE Employees SET salary = 85000.0 WHERE id = 2;

DELETE FROM Employees WHERE id = 4;

SELECT * FROM Employees;
