#ifndef MAINTENANCE_STAFF_H
#define MAINTENANCE_STAFF_H

#include <iostream>
#include <string>
#include "User.h"

// MaintenanceStaff class inherits common properties from User
class MaintenanceStaff : public User {
private:
    std::string specialization; // e.g., Electrical, Plumbing, Furniture, Cleaning

public:
    // Default constructor
    MaintenanceStaff() : User("", "", "MaintenanceStaff") {
        specialization = "";
    }

    // Parameterized constructor calling the base User constructor
    MaintenanceStaff(const std::string& userId, const std::string& name, const std::string& specialization)
        : User(userId, name, "MaintenanceStaff") {
        this->specialization = specialization;
    }

    // Getter and setter for specialization
    std::string getSpecialization() const {
        return specialization;
    }

    void setSpecialization(const std::string& specialization) {
        this->specialization = specialization;
    }

    // Override displayInfo to include staff-specific details
    void displayInfo() const override {
        User::displayInfo();
        std::cout << "Skill   : " << specialization << "\n";
    }
};

#endif
