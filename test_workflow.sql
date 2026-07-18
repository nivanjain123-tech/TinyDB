CREATE TABLE Student(
id INT,
name TEXT,
cgpa DOUBLE
);

INSERT INTO Student VALUES(1,"Nivan",8.5);
INSERT INTO Student VALUES(2,"Rahul",9.1);

SELECT * FROM Student;

UPDATE Student
SET cgpa=9.8
WHERE id=1;

DELETE FROM Student
WHERE id=2;

SELECT * FROM Student;

DROP TABLE Student;
