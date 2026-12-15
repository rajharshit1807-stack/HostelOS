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
    Warden() : User("", "", "Warden") {
        hostelBlock = "";
    }

    // Parameterized constructor calling the base User constructor
    Warden(const std::string& userId, const std::string& name, const std::string& hostelBlock)
        : User(userId, name, "Warden") {
        this->hostelBlock = hostelBlock;
    }

    // Getter and setter for hostelBlock
    std::string getHostelBlock() const {
        return hostelBlock;
    }

    void setHostelBlock(const std::string& hostelBlock) {
        this->hostelBlock = hostelBlock;
    }

    // Override displayInfo to include warden-specific details
    void displayInfo() const override {
        User::displayInfo();
        std::cout << "Block   : " << hostelBlock << "\n";
    }
};

#endif
