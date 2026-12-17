#ifndef STUDENT_PROFILE_H
#define STUDENT_PROFILE_H

#include <cctype>
#include <iostream>
#include <string>

// Persistent student profile record matching PRD v2.0 students.csv:
// studentId,userId,rollNumber,preferredRoomId
class StudentProfile {
private:
    std::string studentId;
    std::string userId;
    std::string rollNumber;
    std::string preferredRoomId;
    bool valid;

    static bool isBlank(const std::string& text) {
        for (char ch : text) {
            if (!std::isspace(static_cast<unsigned char>(ch))) {
                return false;
            }
        }
        return true;
    }

public:
    StudentProfile() : valid(false) {}

    StudentProfile(const std::string& studentId,
                   const std::string& userId,
                   const std::string& rollNumber,
                   const std::string& preferredRoomId = "")
        : valid(false) {
        if (isBlank(studentId) || isBlank(userId) || isBlank(rollNumber)) {
            return;
        }
        this->studentId = studentId;
        this->userId = userId;
        this->rollNumber = rollNumber;
        this->preferredRoomId = preferredRoomId;
        this->valid = true;
    }

    bool isValid() const { return valid; }
    std::string getStudentId() const { return studentId; }
    std::string getUserId() const { return userId; }
    std::string getRollNumber() const { return rollNumber; }
    std::string getPreferredRoomId() const { return preferredRoomId; }

    void setPreferredRoomId(const std::string& roomId) {
        if (valid) {
            preferredRoomId = roomId;
        }
    }

    void display() const {
        if (!valid) {
            std::cout << "Invalid student profile.\n";
            return;
        }
        std::cout << "Student ID: " << studentId
                  << " | User ID: " << userId
                  << " | Roll No: " << rollNumber
                  << " | Preferred Room: " << (preferredRoomId.empty() ? "None" : preferredRoomId)
                  << "\n";
    }
};

#endif
