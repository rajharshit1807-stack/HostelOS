#ifndef AUTH_SESSION_H
#define AUTH_SESSION_H

#include <ctime>
#include <string>

// Authenticated server-side session token context (used by console and future Crow middleware)
struct AuthSession {
    std::string token;
    std::string userId;
    std::string studentId; // Populated only for Student accounts; empty for Wardens
    std::string role;      // Student | Warden
    std::string name;
    std::time_t createdAt = 0;
    std::time_t expiresAt = 0;
    bool valid = false;

    bool isExpired(std::time_t now = std::time(nullptr)) const {
        return !valid || now <= 0 || now >= expiresAt;
    }

    std::string getEffectiveActorId() const {
        return (role == "Student" && !studentId.empty()) ? studentId : userId;
    }
};

#endif
