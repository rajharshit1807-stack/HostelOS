#ifndef STUDENT_H
#define STUDENT_H

#include <iostream>
#include <string>
#include "User.h"

// Student class inherits common properties from User
class Student : public User {
private:
    std::string roomNumber;

public:
    // Default constructor
    Student() : User() {
        roomNumber = "";
    }

    // Parameterized constructor calling the base User constructor
    Student(const std::string& userId, const std::string& name, const std::string& roomNumber)
        : User(userId, name, "Student") {
        if (!User::isValid()) {
            this->roomNumber = "";
            return;
        }
        if (isBlank(roomNumber)) {
            std::cout << "Error: Student room number cannot be empty.\n";
            this->roomNumber = "";
            markInvalid();
            return;
        }
        this->roomNumber = roomNumber;
    }

    // Getter and setter for roomNumber
    std::string getRoomNumber() const {
        return roomNumber;
    }

    bool setRoomNumber(const std::string& roomNumber) {
        if (isBlank(roomNumber)) {
            std::cout << "Error: Room number cannot be empty.\n";
            return false;
        }
        this->roomNumber = roomNumber;
        return true;
    }

    // Override displayInfo to include student-specific details
    void displayInfo() const override {
        if (!isValid()) {
            std::cout << "Student record is invalid.\n";
            return;
        }
        User::displayInfo();
        std::cout << "Room No : " << roomNumber << "\n";
    }
};

#endif
