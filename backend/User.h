#ifndef USER_H
#define USER_H

#include <cctype>
#include <iostream>
#include <string>

// Base class representing a HostelOS user (Student or Warden)
class User {
private:
    std::string userId;
    std::string name;
    std::string role;
    bool valid;

protected:
    // Helper to check if a string is empty or contains only whitespace
    static bool isBlank(const std::string& text) {
        for (char ch : text) {
            if (!std::isspace(static_cast<unsigned char>(ch))) {
                return false;
            }
        }
        return true;
    }

    static bool isValidRole(const std::string& role) {
        return role == "Student" || role == "Warden";
    }

    void markInvalid() {
        valid = false;
    }

public:
    // Default constructor
    User() {
        userId = "";
        name = "";
        role = "";
        valid = false;
    }

    // Parameterized constructor with required-field and role validation
    User(const std::string& userId, const std::string& name, const std::string& role) {
        if (isBlank(userId) || isBlank(name) || !isValidRole(role)) {
            std::cout << "Error: Invalid user details (ID, name, and valid role are required).\n";
            this->userId = "";
            this->name = "";
            this->role = "";
            this->valid = false;
            return;
        }
        this->userId = userId;
        this->name = name;
        this->role = role;
        this->valid = true;
    }

    // Virtual destructor for safe inheritance
    virtual ~User() {}

    bool isValid() const {
        return valid;
    }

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

    // Setter with validation (userId and role remain immutable after construction)
    bool setName(const std::string& name) {
        if (isBlank(name)) {
            std::cout << "Error: Name cannot be empty.\n";
            return false;
        }
        this->name = name;
        return true;
    }

    // Virtual method overridden by derived classes (polymorphism)
    virtual void displayInfo() const {
        if (!valid) {
            std::cout << "User record is invalid.\n";
            return;
        }
        std::cout << "User ID : " << userId << "\n";
        std::cout << "Name    : " << name << "\n";
        std::cout << "Role    : " << role << "\n";
    }
};

#endif
