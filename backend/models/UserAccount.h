#ifndef USER_ACCOUNT_H
#define USER_ACCOUNT_H

#include <cctype>
#include <ctime>
#include <iostream>
#include <string>
#include "security/PasswordHasher.h"
#include "storage/CsvUtils.h"
#include "utils/DisplayFormat.h"

// Public-facing safe user DTO (contains no password hash or credential secrets)
struct PublicUserView {
    std::string userId;
    std::string name;
    std::string role;
    std::string approvalStatus;
    bool active = false;
    std::time_t createdAt = 0;

    void display() const {
        std::cout << userId << " | " << name
                  << " | Role: " << role
                  << " | Approval: " << approvalStatus
                  << " | Active: " << (active ? "Yes" : "No")
                  << " | Created(IST): " << DisplayFormat::formatDateIST(createdAt) << "\n";
    }
};

// Persistent account record matching PRD v2.0 users.csv:
// userId,name,role,passwordHash,approvalStatus,active,createdAt
// Note: passwordHash is never printed or exposed in display/analytics helpers.
class UserAccount {
private:
    std::string userId;
    std::string name;
    std::string role;           // Student | Warden
    std::string passwordHash;   // PHC Argon2id hash string
    std::string approvalStatus; // Pending | Approved | Rejected
    bool active;
    std::time_t createdAt;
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
    static bool isValidRole(const std::string& r) {
        return r == "Student" || r == "Warden";
    }

    static bool isValidApprovalStatus(const std::string& s) {
        return s == "Pending" || s == "Approved" || s == "Rejected";
    }

    UserAccount() : active(false), createdAt(0), valid(false) {}

    UserAccount(const std::string& userId,
                const std::string& name,
                const std::string& role,
                const std::string& passwordHash,
                const std::string& approvalStatus,
                bool active,
                std::time_t createdAt)
        : active(false), createdAt(0), valid(false) {
        if (isBlank(userId) || isBlank(name) || !isValidRole(role) ||
            !PasswordHasher::isValidStoredHashFormat(passwordHash) ||
            !isValidApprovalStatus(approvalStatus) || createdAt <= 0) {
            return;
        }
        this->userId = userId;
        this->name = name;
        this->role = role;
        this->passwordHash = passwordHash;
        this->approvalStatus = approvalStatus;
        this->active = active;
        this->createdAt = createdAt;
        this->valid = true;
    }

    bool isValid() const { return valid; }
    std::string getUserId() const { return userId; }
    std::string getName() const { return name; }
    std::string getRole() const { return role; }
    std::string getPasswordHash() const { return passwordHash; }
    std::string getApprovalStatus() const { return approvalStatus; }
    bool isActive() const { return active; }
    std::time_t getCreatedAt() const { return createdAt; }

    bool canAuthenticate() const {
        return valid && active && approvalStatus == "Approved";
    }

    PublicUserView toPublicView() const {
        PublicUserView v;
        v.userId = userId;
        v.name = name;
        v.role = role;
        v.approvalStatus = approvalStatus;
        v.active = active;
        v.createdAt = createdAt;
        return v;
    }

    bool setName(const std::string& newName) {
        if (!valid || isBlank(newName)) {
            return false;
        }
        name = newName;
        return true;
    }

    bool setPasswordHash(const std::string& newHash) {
        if (!valid || !PasswordHasher::isValidStoredHashFormat(newHash)) {
            return false;
        }
        passwordHash = newHash;
        return true;
    }

    bool setApprovalStatus(const std::string& newStatus) {
        if (!valid || !isValidApprovalStatus(newStatus)) {
            return false;
        }
        approvalStatus = newStatus;
        return true;
    }

    void setActive(bool isActiveFlag) {
        if (valid) {
            active = isActiveFlag;
        }
    }

    void displaySafe() const {
        if (!valid) {
            std::cout << "Invalid user account.\n";
            return;
        }
        std::cout << userId << " | " << name
                  << " | Role: " << role
                  << " | Approval: " << approvalStatus
                  << " | Active: " << (active ? "Yes" : "No")
                  << " | Created(IST): " << DisplayFormat::formatDateIST(createdAt) << "\n";
    }
};

#endif
