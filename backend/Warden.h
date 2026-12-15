#ifndef WARDEN_H
#define WARDEN_H

#include <iostream>
#include <string>
#include "User.h"

// Warden class inherits common properties from User
class Warden : public User {
private:
    std::string hostelBlock;

public:
    // Default constructor
    Warden() : User() {
        hostelBlock = "";
    }

    // Parameterized constructor calling the base User constructor
    Warden(const std::string& userId, const std::string& name, const std::string& hostelBlock)
        : User(userId, name, "Warden") {
        if (!User::isValid()) {
            this->hostelBlock = "";
            return;
        }
        if (isBlank(hostelBlock)) {
            std::cout << "Error: Warden hostel block cannot be empty.\n";
            this->hostelBlock = "";
            markInvalid();
            return;
        }
        this->hostelBlock = hostelBlock;
    }

    // Getter and setter for hostelBlock
    std::string getHostelBlock() const {
        return hostelBlock;
    }

    bool setHostelBlock(const std::string& hostelBlock) {
        if (isBlank(hostelBlock)) {
            std::cout << "Error: Hostel block cannot be empty.\n";
            return false;
        }
        this->hostelBlock = hostelBlock;
        return true;
    }

    // Override displayInfo to include warden-specific details
    void displayInfo() const override {
        if (!isValid()) {
            std::cout << "Warden record is invalid.\n";
            return;
        }
        User::displayInfo();
        std::cout << "Block   : " << hostelBlock << "\n";
    }
};

#endif
