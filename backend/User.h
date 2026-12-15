#ifndef USER_H
#define USER_H

#include <iostream>
#include <string>

// Base class representing any user in HostelOS (Student, Warden, or MaintenanceStaff)
class User {
private:
    std::string userId;
    std::string name;
    std::string role;

public:
    // Default constructor
    User() {
        userId = "";
        name = "";
        role = "";
    }

    // Parameterized constructor
    User(const std::string& userId, const std::string& name, const std::string& role) {
        this->userId = userId;
        this->name = name;
        this->role = role;
    }

    // Virtual destructor for safe inheritance
    virtual ~User() {}

    // Getters (encapsulation: controlled read access to private members)
    std::string getUserId() const {
        return userId;
    }

    std::string getName() const {
        return name;
    }

    std::string getRole() const {
        return role;
    }

    // Setters (role is fixed after construction and cannot be changed arbitrarily)
    void setUserId(const std::string& userId) {
        this->userId = userId;
    }

    void setName(const std::string& name) {
        this->name = name;
    }

    // Virtual method that derived classes can override (polymorphism)
    virtual void displayInfo() const {
        std::cout << "User ID : " << userId << "\n";
        std::cout << "Name    : " << name << "\n";
        std::cout << "Role    : " << role << "\n";
    }
};

#endif
