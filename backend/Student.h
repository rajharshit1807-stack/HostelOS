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
    Student() : User("", "", "Student") {
        roomNumber = "";
    }

    // Parameterized constructor calling the base User constructor
    Student(const std::string& userId, const std::string& name, const std::string& roomNumber)
        : User(userId, name, "Student") {
        this->roomNumber = roomNumber;
    }

    // Getter and setter for roomNumber
    std::string getRoomNumber() const {
        return roomNumber;
    }

    void setRoomNumber(const std::string& roomNumber) {
        this->roomNumber = roomNumber;
    }

    // Override displayInfo to include student-specific details
    void displayInfo() const override {
        User::displayInfo();
        std::cout << "Room No : " << roomNumber << "\n";
    }
};

#endif
