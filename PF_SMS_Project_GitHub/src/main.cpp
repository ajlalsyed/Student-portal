/*
================================================================================
  PROJECT:      Student Management System (SMS) - Pure C++ Backend & GUI Server
  INSTITUTION:  Air University, Karachi - National Cyber Security Academy
  COURSE:       CS-111 L Programming Fundamentals (Fall 2026)
  DESCRIPTION:
      This C++ application implements the complete backend logic and embedded
      HTTP server for the Student Management System (SMS).
      - Three user roles: Admin, Teacher, and Student.
      - Uses 2D arrays to store tabular marks, grade points, and letter grades.
      - Links teachers and students via unique IDs.
      - Persists data in text files (teachers.txt, students.txt), binary files
        (teachers.bin, students.bin), and encrypted files (teachers.enc,
        students.enc), and supports CSV export.
      - Serves a light-themed HTML/CSS/JS GUI over localhost via WinSock2.
      - Compatible with both MinGW g++ (-lws2_32) and Microsoft Visual Studio.
================================================================================
*/

#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "shell32.lib")
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

// ============================================================================
// Global Constants & Data Storage Structures (2D Arrays & Linked Records)
// ============================================================================

const int MAX_TEACHERS = 100;
const int MAX_STUDENTS = 200;
const int MAX_SUBJECTS = 5;
const double PASS_CGPA_THRESHOLD = 2.0;

const char* SUBJECT_NAMES[MAX_SUBJECTS] = {
    "Programming Fundamentals",
    "ICT",
    "Applied Physics",
    "Calculus",
    "Functional English"
};

const int SUBJECT_CREDITS[MAX_SUBJECTS] = { 4, 3, 3, 3, 3 };

struct Teacher {
    char id[16];
    char name[48];
    char subjects[96];
    char assignedClass[24];
    char pin[16];
};

struct Student {
    char id[8];          // 4-digit unique ID (e.g., "0012", "1234")
    char name[24];       // Max 20 characters + null terminator
    char studentClass[24];
    double cgpa;
    double sem1Gpa;
    double sem2Gpa;
    char pin[16];
};

// Core in-memory arrays
Teacher teachers[MAX_TEACHERS];
int teacherCount = 0;

Student students[MAX_STUDENTS];
int studentCount = 0;

// 2D Arrays required by the implementation plan (tabular marks, grade points, grades)
double studentMarks[MAX_STUDENTS][MAX_SUBJECTS];
double studentGradePoints[MAX_STUDENTS][MAX_SUBJECTS];
char studentGrades[MAX_STUDENTS][MAX_SUBJECTS][4];

// Paths & Runtime Secrets (loaded from config/secrets.env, ignored by Git)
std::string DATA_DIR = "data";
std::string WEB_DIR = "web";
std::string CONFIG_DIR = "config";

std::string ADMIN_USERNAME = "admin";
std::string ADMIN_PASSWORD = "";
std::string DEFAULT_USER_PIN = "";
std::string ENCRYPTION_KEY = "";
std::string API_KEY = "";

// ============================================================================
// String & Utility Helpers
// ============================================================================

/*
 * Function: trimString
 * Purpose:  Removes leading and trailing whitespace from a string.
 */
std::string trimString(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        start++;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        end--;
    }
    return s.substr(start, end - start);
}

/*
 * Function: toLowerStr
 * Purpose:  Converts a string to lowercase for case-insensitive search.
 */
std::string toLowerStr(const std::string& s) {
    std::string out = s;
    for (size_t i = 0; i < out.size(); i++) {
        out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(out[i])));
    }
    return out;
}

/*
 * Function: safeCopy
 * Purpose:  Safely copies a C-string into a fixed-size character buffer.
 */
void safeCopy(char* dest, size_t destSize, const std::string& src) {
    if (destSize == 0) return;
    std::strncpy(dest, src.c_str(), destSize - 1);
    dest[destSize - 1] = '\0';
}

/*
 * Function: escapeJson
 * Purpose:  Escapes special JSON characters in a string value.
 */
std::string escapeJson(const std::string& input) {
    std::string out;
    out.reserve(input.size() + 8);
    for (size_t i = 0; i < input.size(); i++) {
        char c = input[i];
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}

/*
 * Function: formatDouble
 * Purpose:  Formats a floating-point number to 2 decimal places.
 */
std::string formatDouble(double val, int precision = 2) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(precision) << val;
    return oss.str();
}

/*
 * Function: splitLine
 * Purpose:  Splits a delimiter-separated line into string tokens.
 */
std::vector<std::string> splitLine(const std::string& line, char delim) {
    std::vector<std::string> parts;
    std::string current;
    for (size_t i = 0; i < line.size(); i++) {
        if (line[i] == delim) {
            parts.push_back(current);
            current.clear();
        } else if (line[i] != '\r') {
            current += line[i];
        }
    }
    parts.push_back(current);
    return parts;
}

/*
 * Function: isValidFourDigitId
 * Purpose:  Validates that a student ID consists of exactly 4 numeric digits.
 */
bool isValidFourDigitId(const std::string& id) {
    if (id.size() != 4) return false;
    for (size_t i = 0; i < 4; i++) {
        if (!std::isdigit(static_cast<unsigned char>(id[i]))) return false;
    }
    return true;
}

/*
 * Function: findTeacherIndexById
 * Purpose:  Finds a teacher's array index using their unique Teacher ID.
 * Returns:  Index >= 0 if found, or -1 if not found.
 */
int findTeacherIndexById(const char* id) {
    for (int i = 0; i < teacherCount; i++) {
        if (std::strcmp(teachers[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

/*
 * Function: findStudentIndexById
 * Purpose:  Finds a student's array index using their unique 4-digit ID.
 * Returns:  Index >= 0 if found, or -1 if not found.
 */
int findStudentIndexById(const char* id) {
    for (int i = 0; i < studentCount; i++) {
        if (std::strcmp(students[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

// ============================================================================
// Core Academic Functions (PDF Page 5: calculate, calculateCGPA, etc.)
// ============================================================================

/*
 * Function: marksToGrade
 * Purpose:  Converts numeric marks (0-100) into a letter grade and grade point.
 */
void marksToGrade(double marks, char* outGrade, size_t gradeSize, double& outPoint) {
    if (marks >= 85.0)      { safeCopy(outGrade, gradeSize, "A");  outPoint = 4.00; }
    else if (marks >= 80.0) { safeCopy(outGrade, gradeSize, "A-"); outPoint = 3.67; }
    else if (marks >= 75.0) { safeCopy(outGrade, gradeSize, "B+"); outPoint = 3.33; }
    else if (marks >= 71.0) { safeCopy(outGrade, gradeSize, "B");  outPoint = 3.00; }
    else if (marks >= 68.0) { safeCopy(outGrade, gradeSize, "B-"); outPoint = 2.67; }
    else if (marks >= 64.0) { safeCopy(outGrade, gradeSize, "C+"); outPoint = 2.33; }
    else if (marks >= 61.0) { safeCopy(outGrade, gradeSize, "C");  outPoint = 2.00; }
    else if (marks >= 58.0) { safeCopy(outGrade, gradeSize, "C-"); outPoint = 1.67; }
    else if (marks >= 54.0) { safeCopy(outGrade, gradeSize, "D+"); outPoint = 1.33; }
    else if (marks >= 50.0) { safeCopy(outGrade, gradeSize, "D");  outPoint = 1.00; }
    else                    { safeCopy(outGrade, gradeSize, "F");  outPoint = 0.00; }
}

/*
 * Function: calculate
 * Purpose:  Calculates letter grades and grade points for all subjects of a
 *           student from the 2D studentMarks array.
 */
void calculate(int studentIndex) {
    if (studentIndex < 0 || studentIndex >= studentCount) return;
    for (int s = 0; s < MAX_SUBJECTS; s++) {
        double m = studentMarks[studentIndex][s];
        if (m < 0.0) m = 0.0;
        if (m > 100.0) m = 100.0;
        studentMarks[studentIndex][s] = m;
        marksToGrade(
            m,
            studentGrades[studentIndex][s],
            sizeof(studentGrades[studentIndex][s]),
            studentGradePoints[studentIndex][s]
        );
    }
}

/*
 * Function: calculateCGPA
 * Purpose:  Computes and stores the weighted CGPA for an individual student
 *           based on their subject grade points and credit hours.
 */
double calculateCGPA(int studentIndex) {
    if (studentIndex < 0 || studentIndex >= studentCount) return 0.0;
    double totalWeightedPoints = 0.0;
    int totalCredits = 0;
    for (int s = 0; s < MAX_SUBJECTS; s++) {
        totalWeightedPoints += studentGradePoints[studentIndex][s] * SUBJECT_CREDITS[s];
        totalCredits += SUBJECT_CREDITS[s];
    }
    double gpa = (totalCredits > 0) ? (totalWeightedPoints / totalCredits) : 0.0;
    // Keep 2-decimal precision consistency
    gpa = static_cast<int>(gpa * 100.0 + 0.5) / 100.0;
    students[studentIndex].cgpa = gpa;
    return gpa;
}

/*
 * Function: averageCGPA
 * Purpose:  Computes the average CGPA across all registered students.
 */
double averageCGPA() {
    if (studentCount == 0) return 0.0;
    double sum = 0.0;
    for (int i = 0; i < studentCount; i++) {
        sum += students[i].cgpa;
    }
    return sum / studentCount;
}

/*
 * Function: listPassedStudents
 * Purpose:  Filters indices of all students with CGPA >= 2.0.
 * Returns:  Number of passed students stored in outIndices.
 */
int listPassedStudents(int outIndices[], int maxOut) {
    int count = 0;
    for (int i = 0; i < studentCount && count < maxOut; i++) {
        if (students[i].cgpa >= PASS_CGPA_THRESHOLD) {
            outIndices[count++] = i;
        }
    }
    return count;
}

/*
 * Function: listFailedStudents
 * Purpose:  Filters indices of all students with CGPA < 2.0.
 * Returns:  Number of failed students stored in outIndices.
 */
int listFailedStudents(int outIndices[], int maxOut) {
    int count = 0;
    for (int i = 0; i < studentCount && count < maxOut; i++) {
        if (students[i].cgpa < PASS_CGPA_THRESHOLD) {
            outIndices[count++] = i;
        }
    }
    return count;
}

/*
 * Function: sortStudentsByCGPA
 * Purpose:  Sorts an array of student indices in ascending or descending order
 *           by CGPA using Bubble Sort.
 */
void sortStudentsByCGPA(int indices[], int count, bool ascending) {
    for (int i = 0; i < count - 1; i++) {
        for (int j = 0; j < count - i - 1; j++) {
            double gpaA = students[indices[j]].cgpa;
            double gpaB = students[indices[j + 1]].cgpa;
            bool shouldSwap = ascending ? (gpaA > gpaB) : (gpaA < gpaB);
            if (shouldSwap) {
                int tmp = indices[j];
                indices[j] = indices[j + 1];
                indices[j + 1] = tmp;
            }
        }
    }
}

/*
 * Function: viewCGPA
 * Purpose:  Returns the overall CGPA of a specific student by index.
 */
double viewCGPA(int studentIndex) {
    if (studentIndex < 0 || studentIndex >= studentCount) return 0.0;
    return students[studentIndex].cgpa;
}

/*
 * Function: viewGrades
 * Purpose:  Builds a JSON array string of subject-wise marks, grades, and
 *           grade points for a specific student.
 */
std::string viewGrades(int studentIndex) {
    if (studentIndex < 0 || studentIndex >= studentCount) return "[]";
    std::ostringstream oss;
    oss << "[";
    for (int s = 0; s < MAX_SUBJECTS; s++) {
        if (s > 0) oss << ",";
        oss << "{"
            << "\"subject\":\"" << escapeJson(SUBJECT_NAMES[s]) << "\","
            << "\"credits\":" << SUBJECT_CREDITS[s] << ","
            << "\"marks\":" << formatDouble(studentMarks[studentIndex][s], 1) << ","
            << "\"grade\":\"" << escapeJson(studentGrades[studentIndex][s]) << "\","
            << "\"gradePoint\":" << formatDouble(studentGradePoints[studentIndex][s], 2)
            << "}";
    }
    oss << "]";
    return oss.str();
}

// ============================================================================
// File Handling: Text, Binary, Encryption/Decryption, and CSV Export
// ============================================================================

/*
 * Function: ensureDataDirectory
 * Purpose:  Ensures the data directory exists on disk.
 */
void ensureDataDirectory() {
    CreateDirectoryA(DATA_DIR.c_str(), NULL);
}

/*
 * Function: saveTeachersToFile
 * Purpose:  Writes all teacher records to data/teachers.txt for persistence.
 */
bool saveTeachersToFile() {
    ensureDataDirectory();
    std::ofstream out((DATA_DIR + "/teachers.txt").c_str());
    if (!out.is_open()) return false;
    for (int i = 0; i < teacherCount; i++) {
        out << teachers[i].id << "|"
            << teachers[i].name << "|"
            << teachers[i].subjects << "|"
            << teachers[i].assignedClass << "|"
            << teachers[i].pin << "\n";
    }
    out.close();
    return true;
}

/*
 * Function: loadTeachersFromFile
 * Purpose:  Loads all teacher records from data/teachers.txt into memory.
 */
bool loadTeachersFromFile() {
    std::ifstream in((DATA_DIR + "/teachers.txt").c_str());
    if (!in.is_open()) return false;
    teacherCount = 0;
    std::string line;
    while (std::getline(in, line) && teacherCount < MAX_TEACHERS) {
        line = trimString(line);
        if (line.empty()) continue;
        std::vector<std::string> parts = splitLine(line, '|');
        if (parts.size() < 4) continue;
        safeCopy(teachers[teacherCount].id, sizeof(teachers[teacherCount].id), trimString(parts[0]));
        safeCopy(teachers[teacherCount].name, sizeof(teachers[teacherCount].name), trimString(parts[1]));
        safeCopy(teachers[teacherCount].subjects, sizeof(teachers[teacherCount].subjects), trimString(parts[2]));
        safeCopy(teachers[teacherCount].assignedClass, sizeof(teachers[teacherCount].assignedClass), trimString(parts[3]));
        std::string pinVal = (parts.size() >= 5 && !trimString(parts[4]).empty()) ? trimString(parts[4]) : DEFAULT_USER_PIN;
        safeCopy(teachers[teacherCount].pin, sizeof(teachers[teacherCount].pin), pinVal);
        teacherCount++;
    }
    in.close();
    return true;
}

/*
 * Function: saveStudentsToFile
 * Purpose:  Writes all student records, 2D marks/grades, and CGPAs to data/students.txt.
 */
bool saveStudentsToFile() {
    ensureDataDirectory();
    std::ofstream out((DATA_DIR + "/students.txt").c_str());
    if (!out.is_open()) return false;
    for (int i = 0; i < studentCount; i++) {
        out << students[i].id << "|"
            << students[i].name << "|"
            << students[i].studentClass << "|";
        for (int s = 0; s < MAX_SUBJECTS; s++) {
            out << formatDouble(studentMarks[i][s], 1);
            if (s < MAX_SUBJECTS - 1) out << ",";
        }
        out << "|" << formatDouble(students[i].cgpa, 2)
            << "|" << formatDouble(students[i].sem1Gpa, 2)
            << "|" << formatDouble(students[i].sem2Gpa, 2)
            << "|" << students[i].pin << "\n";
    }
    out.close();
    return true;
}

/*
 * Function: loadStudentsFromFile
 * Purpose:  Loads all student records and populates 2D arrays from data/students.txt.
 */
bool loadStudentsFromFile() {
    std::ifstream in((DATA_DIR + "/students.txt").c_str());
    if (!in.is_open()) return false;
    studentCount = 0;
    std::string line;
    while (std::getline(in, line) && studentCount < MAX_STUDENTS) {
        line = trimString(line);
        if (line.empty()) continue;
        std::vector<std::string> parts = splitLine(line, '|');
        if (parts.size() < 4) continue;

        safeCopy(students[studentCount].id, sizeof(students[studentCount].id), trimString(parts[0]));
        safeCopy(students[studentCount].name, sizeof(students[studentCount].name), trimString(parts[1]).substr(0, 20));
        safeCopy(students[studentCount].studentClass, sizeof(students[studentCount].studentClass), trimString(parts[2]));

        std::vector<std::string> marksParts = splitLine(parts[3], ',');
        for (int s = 0; s < MAX_SUBJECTS; s++) {
            double val = (s < static_cast<int>(marksParts.size())) ? std::atof(marksParts[s].c_str()) : 0.0;
            studentMarks[studentCount][s] = val;
        }

        students[studentCount].sem1Gpa = (parts.size() >= 6) ? std::atof(parts[5].c_str()) : 3.00;
        students[studentCount].sem2Gpa = (parts.size() >= 7) ? std::atof(parts[6].c_str()) : 3.10;
        std::string pinVal = (parts.size() >= 8 && !trimString(parts[7]).empty()) ? trimString(parts[7]) : DEFAULT_USER_PIN;
        safeCopy(students[studentCount].pin, sizeof(students[studentCount].pin), pinVal);

        studentCount++;
        calculate(studentCount - 1);
        calculateCGPA(studentCount - 1);
    }
    in.close();
    return true;
}

/*
 * Function: saveBinaryFiles
 * Purpose:  Stores teachers, students, and 2D arrays in binary format (.bin)
 *           for faster retrieval and storage (Bonus Task #4).
 */
bool saveBinaryFiles() {
    ensureDataDirectory();
    std::ofstream tOut((DATA_DIR + "/teachers.bin").c_str(), std::ios::binary);
    if (!tOut.is_open()) return false;
    tOut.write(reinterpret_cast<const char*>(&teacherCount), sizeof(teacherCount));
    if (teacherCount > 0) {
        tOut.write(reinterpret_cast<const char*>(teachers), sizeof(Teacher) * teacherCount);
    }
    tOut.close();

    std::ofstream sOut((DATA_DIR + "/students.bin").c_str(), std::ios::binary);
    if (!sOut.is_open()) return false;
    sOut.write(reinterpret_cast<const char*>(&studentCount), sizeof(studentCount));
    if (studentCount > 0) {
        sOut.write(reinterpret_cast<const char*>(students), sizeof(Student) * studentCount);
        sOut.write(reinterpret_cast<const char*>(studentMarks), sizeof(double) * studentCount * MAX_SUBJECTS);
        sOut.write(reinterpret_cast<const char*>(studentGradePoints), sizeof(double) * studentCount * MAX_SUBJECTS);
        sOut.write(reinterpret_cast<const char*>(studentGrades), sizeof(char) * studentCount * MAX_SUBJECTS * 4);
    }
    sOut.close();
    return true;
}

/*
 * Function: loadBinaryFiles
 * Purpose:  Retrieves teachers, students, and 2D arrays from binary files (.bin).
 */
bool loadBinaryFiles() {
    std::ifstream tIn((DATA_DIR + "/teachers.bin").c_str(), std::ios::binary);
    std::ifstream sIn((DATA_DIR + "/students.bin").c_str(), std::ios::binary);
    if (!tIn.is_open() || !sIn.is_open()) return false;

    int newTCount = 0;
    tIn.read(reinterpret_cast<char*>(&newTCount), sizeof(newTCount));
    if (newTCount < 0 || newTCount > MAX_TEACHERS) return false;
    if (newTCount > 0) {
        tIn.read(reinterpret_cast<char*>(teachers), sizeof(Teacher) * newTCount);
    }
    teacherCount = newTCount;

    int newSCount = 0;
    sIn.read(reinterpret_cast<char*>(&newSCount), sizeof(newSCount));
    if (newSCount < 0 || newSCount > MAX_STUDENTS) return false;
    if (newSCount > 0) {
        sIn.read(reinterpret_cast<char*>(students), sizeof(Student) * newSCount);
        sIn.read(reinterpret_cast<char*>(studentMarks), sizeof(double) * newSCount * MAX_SUBJECTS);
        sIn.read(reinterpret_cast<char*>(studentGradePoints), sizeof(double) * newSCount * MAX_SUBJECTS);
        sIn.read(reinterpret_cast<char*>(studentGrades), sizeof(char) * newSCount * MAX_SUBJECTS * 4);
    }
    studentCount = newSCount;
    return true;
}

/*
 * Function: xorTransformFile
 * Purpose:  Applies a rotating-key XOR cipher to transform a file between
 *           plaintext and encrypted form.
 */
bool xorTransformFile(const std::string& srcPath, const std::string& dstPath) {
    std::ifstream in(srcPath.c_str(), std::ios::binary);
    if (!in.is_open()) return false;
    std::vector<char> buffer((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    if (ENCRYPTION_KEY.empty()) return false;
    size_t keyLen = ENCRYPTION_KEY.size();
    for (size_t i = 0; i < buffer.size(); i++) {
        buffer[i] = static_cast<char>(buffer[i] ^ ENCRYPTION_KEY[i % keyLen]);
    }

    std::ofstream out(dstPath.c_str(), std::ios::binary);
    if (!out.is_open()) return false;
    if (!buffer.empty()) {
        out.write(&buffer[0], static_cast<std::streamsize>(buffer.size()));
    }
    out.close();
    return true;
}

/*
 * Function: encryptDataFiles
 * Purpose:  Encrypts teachers.txt and students.txt into teachers.enc and
 *           students.enc to secure sensitive academic records (Bonus Task #4).
 */
bool encryptDataFiles() {
    saveTeachersToFile();
    saveStudentsToFile();
    bool ok1 = xorTransformFile(DATA_DIR + "/teachers.txt", DATA_DIR + "/teachers.enc");
    bool ok2 = xorTransformFile(DATA_DIR + "/students.txt", DATA_DIR + "/students.enc");
    return ok1 && ok2;
}

/*
 * Function: decryptDataFiles
 * Purpose:  Decrypts teachers.enc and students.enc back into text files and
 *           reloads them into memory (Bonus Task #4).
 */
bool decryptDataFiles() {
    bool ok1 = xorTransformFile(DATA_DIR + "/teachers.enc", DATA_DIR + "/teachers.txt");
    bool ok2 = xorTransformFile(DATA_DIR + "/students.enc", DATA_DIR + "/students.txt");
    if (!ok1 || !ok2) return false;
    return loadTeachersFromFile() && loadStudentsFromFile();
}

/*
 * Function: exportStudentsCSV
 * Purpose:  Builds a CSV string of all student records for Excel/spreadsheet use.
 */
std::string exportStudentsCSV() {
    std::ostringstream csv;
    csv << "ID,Name,Class,PF_Marks,PF_Grade,ICT_Marks,ICT_Grade,Physics_Marks,Physics_Grade,Calculus_Marks,Calculus_Grade,English_Marks,English_Grade,CGPA,Status\n";
    for (int i = 0; i < studentCount; i++) {
        csv << "\"" << students[i].id << "\","
            << "\"" << students[i].name << "\","
            << "\"" << students[i].studentClass << "\"";
        for (int s = 0; s < MAX_SUBJECTS; s++) {
            csv << "," << formatDouble(studentMarks[i][s], 1)
                << "," << studentGrades[i][s];
        }
        csv << "," << formatDouble(students[i].cgpa, 2)
            << "," << (students[i].cgpa >= PASS_CGPA_THRESHOLD ? "Passed" : "Failed")
            << "\n";
    }
    return csv.str();
}

/*
 * Function: exportTeachersCSV
 * Purpose:  Builds a CSV string of all teacher records.
 */
std::string exportTeachersCSV() {
    std::ostringstream csv;
    csv << "TeacherID,Name,Subjects,AssignedClass\n";
    for (int i = 0; i < teacherCount; i++) {
        csv << "\"" << teachers[i].id << "\","
            << "\"" << teachers[i].name << "\","
            << "\"" << teachers[i].subjects << "\","
            << "\"" << teachers[i].assignedClass << "\"\n";
    }
    return csv.str();
}

// ============================================================================
// Admin & Teacher CRUD Operations (PDF Page 5)
// ============================================================================

/*
 * Function: addTeacher
 * Purpose:  Adds a new teacher record if ID is unique and persists to file.
 */
bool addTeacher(const std::string& id, const std::string& name,
                const std::string& subjects, const std::string& assignedClass,
                std::string& errMsg) {
    if (teacherCount >= MAX_TEACHERS) {
        errMsg = "Teacher capacity reached.";
        return false;
    }
    std::string cleanId = trimString(id);
    std::string cleanName = trimString(name);
    std::string cleanSubjects = trimString(subjects);
    std::string cleanClass = trimString(assignedClass);

    if (cleanId.empty() || cleanName.empty() || cleanSubjects.empty() || cleanClass.empty()) {
        errMsg = "All teacher fields are required.";
        return false;
    }
    if (findTeacherIndexById(cleanId.c_str()) != -1) {
        errMsg = "Teacher ID already exists.";
        return false;
    }

    safeCopy(teachers[teacherCount].id, sizeof(teachers[teacherCount].id), cleanId);
    safeCopy(teachers[teacherCount].name, sizeof(teachers[teacherCount].name), cleanName);
    safeCopy(teachers[teacherCount].subjects, sizeof(teachers[teacherCount].subjects), cleanSubjects);
    safeCopy(teachers[teacherCount].assignedClass, sizeof(teachers[teacherCount].assignedClass), cleanClass);
    safeCopy(teachers[teacherCount].pin, sizeof(teachers[teacherCount].pin), DEFAULT_USER_PIN);
    teacherCount++;

    saveTeachersToFile();
    return true;
}

/*
 * Function: deleteTeacher
 * Purpose:  Removes a teacher record by ID and updates data/teachers.txt.
 */
bool deleteTeacher(const std::string& id, std::string& errMsg) {
    int idx = findTeacherIndexById(trimString(id).c_str());
    if (idx == -1) {
        errMsg = "Teacher ID not found.";
        return false;
    }
    for (int i = idx; i < teacherCount - 1; i++) {
        teachers[i] = teachers[i + 1];
    }
    teacherCount--;
    saveTeachersToFile();
    return true;
}

/*
 * Function: addStudent
 * Purpose:  Adds a new student with 4-digit ID, name (<=20 chars), class, and
 *           subject marks, then computes grades and CGPA.
 */
bool addStudent(const std::string& id, const std::string& name,
                const std::string& studentClass, const double marks[MAX_SUBJECTS],
                std::string& errMsg) {
    if (studentCount >= MAX_STUDENTS) {
        errMsg = "Student capacity reached.";
        return false;
    }
    std::string cleanId = trimString(id);
    std::string cleanName = trimString(name);
    std::string cleanClass = trimString(studentClass);

    if (!isValidFourDigitId(cleanId)) {
        errMsg = "Student ID must be exactly 4 digits (e.g., 0012 or 1234).";
        return false;
    }
    if (cleanName.empty() || cleanName.size() > 20) {
        errMsg = "Student name must be 1 to 20 characters.";
        return false;
    }
    if (cleanClass.empty()) {
        errMsg = "Student class is required (e.g., BSCS-1A).";
        return false;
    }
    if (findStudentIndexById(cleanId.c_str()) != -1) {
        errMsg = "Student ID already exists.";
        return false;
    }

    int idx = studentCount;
    safeCopy(students[idx].id, sizeof(students[idx].id), cleanId);
    safeCopy(students[idx].name, sizeof(students[idx].name), cleanName);
    safeCopy(students[idx].studentClass, sizeof(students[idx].studentClass), cleanClass);
    safeCopy(students[idx].pin, sizeof(students[idx].pin), DEFAULT_USER_PIN);

    for (int s = 0; s < MAX_SUBJECTS; s++) {
        if (marks[s] < 0.0 || marks[s] > 100.0) {
            errMsg = "Subject marks must be between 0 and 100.";
            return false;
        }
        studentMarks[idx][s] = marks[s];
    }

    studentCount++;
    calculate(idx);
    double gpa = calculateCGPA(idx);
    students[idx].sem1Gpa = std::max(0.50, std::min(4.00, gpa - 0.15));
    students[idx].sem2Gpa = std::max(0.50, std::min(4.00, gpa - 0.05));

    saveStudentsToFile();
    return true;
}

/*
 * Function: deleteStudent
 * Purpose:  Deletes a student record and corresponding 2D array rows by ID.
 */
bool deleteStudent(const std::string& id, std::string& errMsg) {
    int idx = findStudentIndexById(trimString(id).c_str());
    if (idx == -1) {
        errMsg = "Student ID not found.";
        return false;
    }
    for (int i = idx; i < studentCount - 1; i++) {
        students[i] = students[i + 1];
        for (int s = 0; s < MAX_SUBJECTS; s++) {
            studentMarks[i][s] = studentMarks[i + 1][s];
            studentGradePoints[i][s] = studentGradePoints[i + 1][s];
            safeCopy(studentGrades[i][s], 4, studentGrades[i + 1][s]);
        }
    }
    studentCount--;
    saveStudentsToFile();
    return true;
}

/*
 * Function: updateStudentMarks
 * Purpose:  Assigns updated marks to a student and recalculates grades & CGPA.
 */
bool updateStudentMarks(const std::string& id, const double marks[MAX_SUBJECTS], std::string& errMsg) {
    int idx = findStudentIndexById(trimString(id).c_str());
    if (idx == -1) {
        errMsg = "Student ID not found.";
        return false;
    }
    for (int s = 0; s < MAX_SUBJECTS; s++) {
        if (marks[s] < 0.0 || marks[s] > 100.0) {
            errMsg = "Marks must be between 0 and 100.";
            return false;
        }
        studentMarks[idx][s] = marks[s];
    }
    calculate(idx);
    calculateCGPA(idx);
    saveStudentsToFile();
    return true;
}

/*
 * Function: seedDefaultRecordsIfMissing
 * Purpose:  Ensures at least 3 teachers and 30 students exist if data files
 *           were missing on first launch (PDF Page 6 requirement).
 */
void seedDefaultRecordsIfMissing() {
    if (!loadTeachersFromFile() || teacherCount == 0) {
        std::string err;
        addTeacher("T101", "Ifra Zaib", "Programming Fundamentals, ICT", "BSCYS-1A", err);
        addTeacher("T102", "Dr. Kamran Ali", "Calculus, Applied Physics", "BSCS-1A", err);
        addTeacher("T103", "Sana Tariq", "Functional English, Communication", "BSSE-1B", err);
        addTeacher("T104", "Bilal Siddiqui", "Programming Fundamentals, Cyber Lab", "BSCYS-1B", err);
        saveTeachersToFile();
    }
    if (!loadStudentsFromFile() || studentCount == 0) {
        struct SeedRow { const char* id; const char* name; const char* cls; double m[5]; };
        SeedRow seeds[32] = {
            {"0012", "Ayesha Khan",      "BSCYS-1A", {88, 84, 79, 86, 82}},
            {"1001", "Ali Raza",         "BSCYS-1A", {76, 72, 69, 74, 78}},
            {"1002", "Hamza Tariq",      "BSCYS-1A", {91, 87, 85, 89, 84}},
            {"1003", "Zainab Malik",     "BSCYS-1A", {65, 68, 62, 64, 70}},
            {"1004", "Usman Farooq",     "BSCYS-1A", {45, 52, 48, 49, 55}},
            {"1005", "Fatima Noor",      "BSCYS-1A", {82, 79, 81, 77, 85}},
            {"1006", "Bilal Ahmed",      "BSCS-1A",  {70, 74, 68, 72, 75}},
            {"1007", "Sara Javed",       "BSCS-1A",  {93, 90, 88, 92, 89}},
            {"1008", "Hassan Raza",      "BSCS-1A",  {58, 61, 56, 60, 63}},
            {"1009", "Maryam Aslam",     "BSCS-1A",  {79, 76, 74, 78, 81}},
            {"1010", "Omar Sheikh",      "BSCS-1A",  {42, 47, 50, 44, 51}},
            {"1011", "Hira Siddiqui",    "BSCS-1A",  {85, 83, 80, 84, 86}},
            {"1012", "Saad Mehmood",     "BSSE-1B",  {72, 69, 71, 68, 74}},
            {"1013", "Areeba Saleem",    "BSSE-1B",  {87, 85, 83, 88, 82}},
            {"1014", "Danish Iqbal",     "BSSE-1B",  {60, 58, 62, 59, 64}},
            {"1015", "Nadia Hussain",    "BSSE-1B",  {77, 75, 73, 76, 79}},
            {"1016", "Talha Nadeem",     "BSSE-1B",  {49, 51, 46, 48, 53}},
            {"1017", "Maham Qureshi",    "BSSE-1B",  {89, 86, 84, 87, 90}},
            {"1018", "Fahad Aziz",       "BSCYS-1B", {67, 65, 69, 66, 71}},
            {"1019", "Komal Anwar",      "BSCYS-1B", {80, 78, 76, 81, 83}},
            {"1020", "Waqas Akram",      "BSCYS-1B", {53, 56, 54, 52, 59}},
            {"1021", "Sanaullah Khan",   "BSCYS-1B", {74, 71, 75, 73, 77}},
            {"1022", "Eman Fatima",      "BSCYS-1B", {90, 88, 86, 91, 87}},
            {"1023", "Arsalan Butt",     "BSCS-1A",  {44, 48, 45, 50, 49}},
            {"1024", "Mahnoor Zafar",    "BSCS-1A",  {83, 81, 79, 82, 84}},
            {"1025", "Zeeshan Haider",   "BSCS-1A",  {69, 72, 67, 70, 73}},
            {"1026", "Laiba Khalid",     "BSSE-1B",  {75, 77, 74, 76, 80}},
            {"1027", "Haris Mansoor",    "BSSE-1B",  {62, 64, 60, 63, 66}},
            {"1028", "Rida Batool",      "BSCYS-1A", {86, 84, 82, 85, 88}},
            {"1029", "Taimoor Shah",     "BSCYS-1A", {55, 58, 52, 54, 60}},
            {"1030", "Anusha Baig",      "BSCYS-1B", {78, 80, 76, 79, 82}},
            {"1031", "Shahzaib Ali",     "BSCYS-1B", {47, 49, 43, 46, 52}}
        };
        std::string err;
        for (int i = 0; i < 32; i++) {
            addStudent(seeds[i].id, seeds[i].name, seeds[i].cls, seeds[i].m, err);
        }
        saveStudentsToFile();
    }
    saveBinaryFiles();
}

// ============================================================================
// Minimal JSON Parsing & Serialization Helpers
// ============================================================================

/*
 * Function: extractJsonString
 * Purpose:  Extracts a string value for a given key from a flat JSON body.
 */
std::string extractJsonString(const std::string& json, const std::string& key) {
    std::string pattern = "\"" + key + "\"";
    size_t pos = json.find(pattern);
    if (pos == std::string::npos) return "";
    size_t colon = json.find(':', pos + pattern.size());
    if (colon == std::string::npos) return "";
    size_t firstQuote = json.find('"', colon + 1);
    if (firstQuote == std::string::npos) return "";
    std::string result;
    for (size_t i = firstQuote + 1; i < json.size(); i++) {
        if (json[i] == '\\' && i + 1 < json.size()) {
            char next = json[i + 1];
            if (next == '"' || next == '\\' || next == '/') result += next;
            else if (next == 'n') result += '\n';
            else if (next == 'r') result += '\r';
            else if (next == 't') result += '\t';
            else result += next;
            i++;
        } else if (json[i] == '"') {
            break;
        } else {
            result += json[i];
        }
    }
    return result;
}

/*
 * Function: extractJsonMarksArray
 * Purpose:  Extracts the 5-element numeric marks array from a JSON payload.
 */
bool extractJsonMarksArray(const std::string& json, double outMarks[MAX_SUBJECTS]) {
    size_t pos = json.find("\"marks\"");
    if (pos == std::string::npos) return false;
    size_t openBracket = json.find('[', pos);
    size_t closeBracket = json.find(']', openBracket);
    if (openBracket == std::string::npos || closeBracket == std::string::npos) return false;
    std::string inside = json.substr(openBracket + 1, closeBracket - openBracket - 1);
    std::vector<std::string> nums = splitLine(inside, ',');
    if (static_cast<int>(nums.size()) < MAX_SUBJECTS) return false;
    for (int s = 0; s < MAX_SUBJECTS; s++) {
        outMarks[s] = std::atof(trimString(nums[s]).c_str());
    }
    return true;
}

/*
 * Function: studentToJson
 * Purpose:  Serializes a single student record (with 2D array marks & grades)
 *           into a JSON object string.
 */
std::string studentToJson(int idx) {
    std::ostringstream oss;
    oss << "{"
        << "\"id\":\"" << escapeJson(students[idx].id) << "\","
        << "\"name\":\"" << escapeJson(students[idx].name) << "\","
        << "\"studentClass\":\"" << escapeJson(students[idx].studentClass) << "\","
        << "\"cgpa\":" << formatDouble(students[idx].cgpa, 2) << ","
        << "\"sem1Gpa\":" << formatDouble(students[idx].sem1Gpa, 2) << ","
        << "\"sem2Gpa\":" << formatDouble(students[idx].sem2Gpa, 2) << ","
        << "\"passed\":" << (students[idx].cgpa >= PASS_CGPA_THRESHOLD ? "true" : "false") << ","
        << "\"grades\":" << viewGrades(idx)
        << "}";
    return oss.str();
}

/*
 * Function: fileExists
 * Purpose:  Checks whether a file exists on disk.
 */
bool fileExists(const std::string& path) {
    std::ifstream f(path.c_str());
    return f.good();
}

// ============================================================================
// HTTP Server & API Routing (Pure C++ WinSock2)
// ============================================================================

std::string urlDecode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) {
            int val = 0;
            std::sscanf(s.substr(i + 1, 2).c_str(), "%x", &val);
            out += static_cast<char>(val);
            i += 2;
        } else if (s[i] == '+') {
            out += ' ';
        } else {
            out += s[i];
        }
    }
    return out;
}

std::string getQueryParam(const std::string& query, const std::string& key) {
    std::vector<std::string> pairs = splitLine(query, '&');
    for (size_t i = 0; i < pairs.size(); i++) {
        size_t eq = pairs[i].find('=');
        if (eq != std::string::npos) {
            std::string k = urlDecode(pairs[i].substr(0, eq));
            if (k == key) {
                return urlDecode(pairs[i].substr(eq + 1));
            }
        }
    }
    return "";
}

std::string buildHttpResponse(int statusCode, const std::string& statusText,
                              const std::string& contentType, const std::string& body,
                              const std::string& extraHeaders = "") {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << statusCode << " " << statusText << "\r\n"
        << "Content-Type: " << contentType << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Access-Control-Allow-Origin: *\r\n"
        << "Cache-Control: no-store\r\n"
        << "Connection: close\r\n"
        << extraHeaders
        << "\r\n"
        << body;
    return oss.str();
}

std::string readTextFile(const std::string& path, bool& ok) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in.is_open()) {
        ok = false;
        return "";
    }
    ok = true;
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

/*
 * Function: handleApiRequest
 * Purpose:  Routes REST API requests from the GUI to the C++ SMS backend functions.
 */
std::string handleApiRequest(const std::string& method, const std::string& path,
                             const std::string& query, const std::string& body) {
    if (method == "POST" && path == "/api/login") {
        std::string role = toLowerStr(trimString(extractJsonString(body, "role")));
        std::string id = trimString(extractJsonString(body, "id"));
        std::string pin = trimString(extractJsonString(body, "pin"));

        if (role == "admin") {
            if (!ADMIN_PASSWORD.empty() && id == ADMIN_USERNAME && pin == ADMIN_PASSWORD) {
                return buildHttpResponse(200, "OK", "application/json",
                    "{\"ok\":true,\"role\":\"admin\",\"id\":\"" + escapeJson(ADMIN_USERNAME) + "\",\"name\":\"System Administrator\"}");
            }
            return buildHttpResponse(401, "Unauthorized", "application/json",
                "{\"ok\":false,\"error\":\"Invalid Admin credentials. Check config/secrets.env.\"}");
        }
        if (role == "teacher") {
            int idx = findTeacherIndexById(id.c_str());
            if (idx != -1 && pin == teachers[idx].pin) {
                std::ostringstream res;
                res << "{\"ok\":true,\"role\":\"teacher\",\"id\":\"" << escapeJson(teachers[idx].id)
                    << "\",\"name\":\"" << escapeJson(teachers[idx].name)
                    << "\",\"assignedClass\":\"" << escapeJson(teachers[idx].assignedClass) << "\"}";
                return buildHttpResponse(200, "OK", "application/json", res.str());
            }
            return buildHttpResponse(401, "Unauthorized", "application/json",
                "{\"ok\":false,\"error\":\"Invalid Teacher ID or PIN (e.g., T101 / 1234).\"}");
        }
        if (role == "student") {
            int idx = findStudentIndexById(id.c_str());
            if (idx != -1 && pin == students[idx].pin) {
                std::ostringstream res;
                res << "{\"ok\":true,\"role\":\"student\",\"id\":\"" << escapeJson(students[idx].id)
                    << "\",\"name\":\"" << escapeJson(students[idx].name)
                    << "\",\"studentClass\":\"" << escapeJson(students[idx].studentClass) << "\"}";
                return buildHttpResponse(200, "OK", "application/json", res.str());
            }
            return buildHttpResponse(401, "Unauthorized", "application/json",
                "{\"ok\":false,\"error\":\"Invalid 4-digit Student ID or PIN (e.g., 0012 / 1234).\"}");
        }
        return buildHttpResponse(400, "Bad Request", "application/json",
            "{\"ok\":false,\"error\":\"Unknown role selected.\"}");
    }

    if (method == "GET" && path == "/api/dashboard") {
        int passedIdx[MAX_STUDENTS], failedIdx[MAX_STUDENTS];
        int passedCount = listPassedStudents(passedIdx, MAX_STUDENTS);
        int failedCount = listFailedStudents(failedIdx, MAX_STUDENTS);
        double avg = averageCGPA();

        double subjectSums[MAX_SUBJECTS] = { 0, 0, 0, 0, 0 };
        for (int i = 0; i < studentCount; i++) {
            for (int s = 0; s < MAX_SUBJECTS; s++) {
                subjectSums[s] += studentMarks[i][s];
            }
        }

        std::ostringstream oss;
        oss << "{"
            << "\"totalTeachers\":" << teacherCount << ","
            << "\"totalStudents\":" << studentCount << ","
            << "\"averageCGPA\":" << formatDouble(avg, 2) << ","
            << "\"passedCount\":" << passedCount << ","
            << "\"failedCount\":" << failedCount << ","
            << "\"binaryExists\":" << (fileExists(DATA_DIR + "/students.bin") ? "true" : "false") << ","
            << "\"encryptedExists\":" << (fileExists(DATA_DIR + "/students.enc") ? "true" : "false") << ","
            << "\"subjects\":[";
        for (int s = 0; s < MAX_SUBJECTS; s++) {
            if (s > 0) oss << ",";
            double subAvg = (studentCount > 0) ? (subjectSums[s] / studentCount) : 0.0;
            oss << "{"
                << "\"name\":\"" << escapeJson(SUBJECT_NAMES[s]) << "\","
                << "\"credits\":" << SUBJECT_CREDITS[s] << ","
                << "\"averageMarks\":" << formatDouble(subAvg, 1)
                << "}";
        }
        oss << "]}";
        return buildHttpResponse(200, "OK", "application/json", oss.str());
    }

    if (method == "GET" && path == "/api/teachers") {
        std::ostringstream oss;
        oss << "{\"teachers\":[";
        for (int i = 0; i < teacherCount; i++) {
            if (i > 0) oss << ",";
            oss << "{"
                << "\"id\":\"" << escapeJson(teachers[i].id) << "\","
                << "\"name\":\"" << escapeJson(teachers[i].name) << "\","
                << "\"subjects\":\"" << escapeJson(teachers[i].subjects) << "\","
                << "\"assignedClass\":\"" << escapeJson(teachers[i].assignedClass) << "\""
                << "}";
        }
        oss << "]}";
        return buildHttpResponse(200, "OK", "application/json", oss.str());
    }

    if (method == "POST" && path == "/api/teachers/add") {
        std::string id = extractJsonString(body, "id");
        std::string name = extractJsonString(body, "name");
        std::string subjects = extractJsonString(body, "subjects");
        std::string assignedClass = extractJsonString(body, "assignedClass");
        std::string err;
        if (addTeacher(id, name, subjects, assignedClass, err)) {
            return buildHttpResponse(200, "OK", "application/json", "{\"ok\":true}");
        }
        return buildHttpResponse(400, "Bad Request", "application/json",
            "{\"ok\":false,\"error\":\"" + escapeJson(err) + "\"}");
    }

    if (method == "POST" && path == "/api/teachers/delete") {
        std::string id = extractJsonString(body, "id");
        std::string err;
        if (deleteTeacher(id, err)) {
            return buildHttpResponse(200, "OK", "application/json", "{\"ok\":true}");
        }
        return buildHttpResponse(404, "Not Found", "application/json",
            "{\"ok\":false,\"error\":\"" + escapeJson(err) + "\"}");
    }

    if (method == "GET" && path == "/api/students") {
        std::string filter = getQueryParam(query, "filter");
        std::string sortOrder = getQueryParam(query, "sort");
        std::string search = toLowerStr(trimString(getQueryParam(query, "search")));

        int indices[MAX_STUDENTS];
        int count = 0;
        if (filter == "passed") {
            count = listPassedStudents(indices, MAX_STUDENTS);
        } else if (filter == "failed") {
            count = listFailedStudents(indices, MAX_STUDENTS);
        } else {
            for (int i = 0; i < studentCount; i++) indices[count++] = i;
        }

        if (sortOrder == "asc") {
            sortStudentsByCGPA(indices, count, true);
        } else if (sortOrder == "desc") {
            sortStudentsByCGPA(indices, count, false);
        }

        std::ostringstream oss;
        oss << "{\"averageCGPA\":" << formatDouble(averageCGPA(), 2) << ",\"students\":[";
        bool first = true;
        for (int i = 0; i < count; i++) {
            int idx = indices[i];
            if (!search.empty()) {
                std::string haystack = toLowerStr(
                    std::string(students[idx].id) + " " +
                    std::string(students[idx].name) + " " +
                    std::string(students[idx].studentClass)
                );
                if (haystack.find(search) == std::string::npos) continue;
            }
            if (!first) oss << ",";
            first = false;
            oss << studentToJson(idx);
        }
        oss << "]}";
        return buildHttpResponse(200, "OK", "application/json", oss.str());
    }

    if (method == "GET" && path == "/api/student") {
        std::string id = trimString(getQueryParam(query, "id"));
        int idx = findStudentIndexById(id.c_str());
        if (idx == -1) {
            return buildHttpResponse(404, "Not Found", "application/json",
                "{\"ok\":false,\"error\":\"Student ID not found.\"}");
        }
        return buildHttpResponse(200, "OK", "application/json",
            "{\"ok\":true,\"student\":" + studentToJson(idx) + "}");
    }

    if (method == "POST" && path == "/api/students/add") {
        std::string id = extractJsonString(body, "id");
        std::string name = extractJsonString(body, "name");
        std::string studentClass = extractJsonString(body, "studentClass");
        double marks[MAX_SUBJECTS] = { 0, 0, 0, 0, 0 };
        if (!extractJsonMarksArray(body, marks)) {
            return buildHttpResponse(400, "Bad Request", "application/json",
                "{\"ok\":false,\"error\":\"Invalid marks array.\"}");
        }
        std::string err;
        if (addStudent(id, name, studentClass, marks, err)) {
            return buildHttpResponse(200, "OK", "application/json", "{\"ok\":true}");
        }
        return buildHttpResponse(400, "Bad Request", "application/json",
            "{\"ok\":false,\"error\":\"" + escapeJson(err) + "\"}");
    }

    if (method == "POST" && path == "/api/students/delete") {
        std::string id = extractJsonString(body, "id");
        std::string err;
        if (deleteStudent(id, err)) {
            return buildHttpResponse(200, "OK", "application/json", "{\"ok\":true}");
        }
        return buildHttpResponse(404, "Not Found", "application/json",
            "{\"ok\":false,\"error\":\"" + escapeJson(err) + "\"}");
    }

    if (method == "POST" && path == "/api/students/marks") {
        std::string id = extractJsonString(body, "id");
        double marks[MAX_SUBJECTS] = { 0, 0, 0, 0, 0 };
        if (!extractJsonMarksArray(body, marks)) {
            return buildHttpResponse(400, "Bad Request", "application/json",
                "{\"ok\":false,\"error\":\"Invalid marks array.\"}");
        }
        std::string err;
        if (updateStudentMarks(id, marks, err)) {
            int idx = findStudentIndexById(id.c_str());
            return buildHttpResponse(200, "OK", "application/json",
                "{\"ok\":true,\"student\":" + studentToJson(idx) + "}");
        }
        return buildHttpResponse(400, "Bad Request", "application/json",
            "{\"ok\":false,\"error\":\"" + escapeJson(err) + "\"}");
    }

    if (method == "GET" && path == "/api/export/students.csv") {
        std::string csv = exportStudentsCSV();
        return buildHttpResponse(200, "OK", "text/csv; charset=utf-8", csv,
            "Content-Disposition: attachment; filename=\"students_export.csv\"\r\n");
    }

    if (method == "GET" && path == "/api/export/teachers.csv") {
        std::string csv = exportTeachersCSV();
        return buildHttpResponse(200, "OK", "text/csv; charset=utf-8", csv,
            "Content-Disposition: attachment; filename=\"teachers_export.csv\"\r\n");
    }

    if (method == "POST" && path == "/api/files/binary/save") {
        if (saveBinaryFiles()) {
            return buildHttpResponse(200, "OK", "application/json",
                "{\"ok\":true,\"message\":\"Saved teachers.bin and students.bin.\"}");
        }
        return buildHttpResponse(500, "Internal Server Error", "application/json",
            "{\"ok\":false,\"error\":\"Failed to write binary files.\"}");
    }

    if (method == "POST" && path == "/api/files/binary/load") {
        if (loadBinaryFiles()) {
            return buildHttpResponse(200, "OK", "application/json",
                "{\"ok\":true,\"message\":\"Loaded records from binary files (.bin).\"}");
        }
        return buildHttpResponse(400, "Bad Request", "application/json",
            "{\"ok\":false,\"error\":\"Binary files not found or unreadable.\"}");
    }

    if (method == "POST" && path == "/api/files/encrypt") {
        if (encryptDataFiles()) {
            return buildHttpResponse(200, "OK", "application/json",
                "{\"ok\":true,\"message\":\"Encrypted teachers.enc and students.enc created.\"}");
        }
        return buildHttpResponse(500, "Internal Server Error", "application/json",
            "{\"ok\":false,\"error\":\"Failed to encrypt data files.\"}");
    }

    if (method == "POST" && path == "/api/files/decrypt") {
        if (decryptDataFiles()) {
            return buildHttpResponse(200, "OK", "application/json",
                "{\"ok\":true,\"message\":\"Decrypted .enc files and reloaded text records.\"}");
        }
        return buildHttpResponse(400, "Bad Request", "application/json",
            "{\"ok\":false,\"error\":\"Encrypted files (.enc) not found. Encrypt first.\"}");
    }

    return buildHttpResponse(404, "Not Found", "application/json",
        "{\"ok\":false,\"error\":\"API endpoint not found.\"}");
}

/*
 * Function: handleClientConnection
 * Purpose:  Parses an incoming HTTP request from a socket and returns either
 *           an API response or a static GUI file from web/.
 */
void handleClientConnection(SOCKET clientSock) {
    std::string rawRequest;
    char buf[4096];
    int headerEndPos = -1;
    int contentLength = 0;

    // Read until full HTTP headers arrive
    while (true) {
        int bytes = recv(clientSock, buf, sizeof(buf), 0);
        if (bytes <= 0) break;
        rawRequest.append(buf, bytes);
        size_t pos = rawRequest.find("\r\n\r\n");
        if (pos != std::string::npos) {
            headerEndPos = static_cast<int>(pos + 4);
            // Parse Content-Length if present
            std::string lowerHeaders = toLowerStr(rawRequest.substr(0, pos));
            size_t clPos = lowerHeaders.find("content-length:");
            if (clPos != std::string::npos) {
                contentLength = std::atoi(lowerHeaders.substr(clPos + 15).c_str());
            }
            break;
        }
        if (rawRequest.size() > 65536) break;
    }

    if (headerEndPos == -1) {
        closesocket(clientSock);
        return;
    }

    // Read remaining HTTP body bytes if Content-Length exceeds first recv
    while (static_cast<int>(rawRequest.size()) - headerEndPos < contentLength) {
        int bytes = recv(clientSock, buf, sizeof(buf), 0);
        if (bytes <= 0) break;
        rawRequest.append(buf, bytes);
    }

    std::string requestLineEnd = "\r\n";
    size_t lineEnd = rawRequest.find(requestLineEnd);
    std::string requestLine = rawRequest.substr(0, lineEnd);
    std::istringstream rls(requestLine);
    std::string method, fullTarget;
    rls >> method >> fullTarget;

    std::string path = fullTarget;
    std::string query;
    size_t qPos = fullTarget.find('?');
    if (qPos != std::string::npos) {
        path = fullTarget.substr(0, qPos);
        query = fullTarget.substr(qPos + 1);
    }

    std::string body = (contentLength > 0 && static_cast<int>(rawRequest.size()) >= headerEndPos + contentLength)
        ? rawRequest.substr(headerEndPos, contentLength)
        : rawRequest.substr(headerEndPos);

    std::string response;
    if (method == "OPTIONS") {
        response = buildHttpResponse(204, "No Content", "text/plain", "");
    } else if (path.rfind("/api/", 0) == 0) {
        response = handleApiRequest(method, path, query, body);
    } else {
        // Static file routing for light-CSS GUI
        std::string filePath;
        std::string contentType = "text/plain; charset=utf-8";
        if (path == "/" || path == "/index.html") {
            filePath = WEB_DIR + "/index.html";
            contentType = "text/html; charset=utf-8";
        } else if (path == "/styles.css") {
            filePath = WEB_DIR + "/styles.css";
            contentType = "text/css; charset=utf-8";
        } else if (path == "/app.js") {
            filePath = WEB_DIR + "/app.js";
            contentType = "application/javascript; charset=utf-8";
        }

        if (!filePath.empty()) {
            bool ok = false;
            std::string fileContent = readTextFile(filePath, ok);
            if (ok) {
                response = buildHttpResponse(200, "OK", contentType, fileContent);
            } else {
                response = buildHttpResponse(404, "Not Found", "text/plain", "Missing GUI file: " + filePath);
            }
        } else {
            response = buildHttpResponse(404, "Not Found", "text/plain", "404 Not Found");
        }
    }

    size_t totalSent = 0;
    while (totalSent < response.size()) {
        int sent = send(clientSock, response.data() + totalSent,
                        static_cast<int>(response.size() - totalSent), 0);
        if (sent <= 0) break;
        totalSent += static_cast<size_t>(sent);
    }
    closesocket(clientSock);
}

/*
 * Function: resolveProjectFolders
 * Purpose:  Locates web/ and data/ folders whether launched from project root
 *           or from a build output subfolder.
 */
void resolveProjectFolders() {
    if (fileExists("web/index.html")) {
        WEB_DIR = "web";
        DATA_DIR = "data";
        CONFIG_DIR = "config";
    } else if (fileExists("../web/index.html")) {
        WEB_DIR = "../web";
        DATA_DIR = "../data";
        CONFIG_DIR = "../config";
    }
}

/*
 * Function: loadSecretsFromEnvFile
 * Purpose:  Loads API keys, passwords, and encryption key from config/secrets.env
 *           (or .env) so sensitive credentials are never committed to GitHub.
 */
void loadSecretsFromEnvFile() {
    std::string candidates[3] = { CONFIG_DIR + "/secrets.env", ".env", "../config/secrets.env" };
    for (int c = 0; c < 3; c++) {
        std::ifstream in(candidates[c].c_str());
        if (!in.is_open()) continue;
        std::string line;
        while (std::getline(in, line)) {
            line = trimString(line);
            if (line.empty() || line[0] == '#') continue;
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = trimString(line.substr(0, eq));
            std::string v = trimString(line.substr(eq + 1));
            if (k == "ADMIN_USERNAME") ADMIN_USERNAME = v;
            else if (k == "ADMIN_PASSWORD") ADMIN_PASSWORD = v;
            else if (k == "DEFAULT_USER_PIN") DEFAULT_USER_PIN = v;
            else if (k == "ENCRYPTION_KEY") ENCRYPTION_KEY = v;
            else if (k == "API_KEY") API_KEY = v;
        }
        in.close();
        break;
    }

    // Also allow OS environment variables to override .env values
    const char* envApi = std::getenv("API_KEY");
    if (envApi && std::strlen(envApi) > 0) API_KEY = envApi;
    const char* envEnc = std::getenv("ENCRYPTION_KEY");
    if (envEnc && std::strlen(envEnc) > 0) ENCRYPTION_KEY = envEnc;
}

// ============================================================================
// Application Entry Point
// ============================================================================

int main(int argc, char* argv[]) {
    int port = 8080;
    bool openBrowser = true;

    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--no-browser") == 0) {
            openBrowser = false;
        } else if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = std::atoi(argv[++i]);
        }
    }

    resolveProjectFolders();
    loadSecretsFromEnvFile();
    seedDefaultRecordsIfMissing();

    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "WSAStartup failed.\n";
        return 1;
    }

    SOCKET serverSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (serverSock == INVALID_SOCKET) {
        std::cerr << "Socket creation failed.\n";
        WSACleanup();
        return 1;
    }

    int opt = 1;
    setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    addr.sin_port = htons(static_cast<u_short>(port));

    if (bind(serverSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        std::cerr << "Bind failed on port " << port << ". Try --port 8081.\n";
        closesocket(serverSock);
        WSACleanup();
        return 1;
    }

    if (listen(serverSock, SOMAXCONN) == SOCKET_ERROR) {
        std::cerr << "Listen failed.\n";
        closesocket(serverSock);
        WSACleanup();
        return 1;
    }

    std::string url = "http://127.0.0.1:" + std::to_string(port);
    std::cout << "=============================================================\n";
    std::cout << "  Student Management System (SMS) - Pure C++ Backend Server  \n";
    std::cout << "  Air University, Karachi | CS-111 L Programming Fundamentals\n";
    std::cout << "=============================================================\n";
    std::cout << "  Teachers Loaded : " << teacherCount << "\n";
    std::cout << "  Students Loaded : " << studentCount << "\n";
    std::cout << "  GUI Running At  : " << url << "\n";
    std::cout << "  Press Ctrl+C in this window to stop the server.\n";
    std::cout << "=============================================================\n";

    if (openBrowser) {
        ShellExecuteA(NULL, "open", url.c_str(), NULL, NULL, SW_SHOWNORMAL);
    }

    while (true) {
        SOCKET clientSock = accept(serverSock, NULL, NULL);
        if (clientSock == INVALID_SOCKET) continue;
        handleClientConnection(clientSock);
    }

    closesocket(serverSock);
    WSACleanup();
    return 0;
}
