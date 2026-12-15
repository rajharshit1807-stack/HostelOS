#ifndef COMPLAINT_H
#define COMPLAINT_H

#include <iostream>
#include <string>

// Represents a single hostel complaint and its lifecycle details
class Complaint {
private:
    std::string complaintId;
    std::string studentId;
    std::string roomNumber;
    std::string category;
    std::string description;
    std::string priority;
    std::string status;
    std::string assignedStaff;
    std::string resolutionNotes;
    bool valid;

    // Maps a valid category to its default priority (never assigns P4 to invalid categories)
    std::string assignPriorityByCategory(const std::string& category) const {
        if (category == "Electrical") {
            return "P1"; // Critical
        } else if (category == "Plumbing") {
            return "P2"; // High
        } else if (category == "Furniture") {
            return "P3"; // Medium
        } else if (category == "Cleaning") {
            return "P4"; // Low
        }
        return "";
    }

public:
    // Validation helpers for category, priority, and status
    static bool isValidCategory(const std::string& category) {
        return category == "Electrical" ||
               category == "Plumbing" ||
               category == "Furniture" ||
               category == "Cleaning";
    }

    static bool isValidPriority(const std::string& priority) {
        return priority == "P1" ||
               priority == "P2" ||
               priority == "P3" ||
               priority == "P4";
    }

    static bool isValidStatus(const std::string& status) {
        return status == "Pending" ||
               status == "Assigned" ||
               status == "In Progress" ||
               status == "Resolved";
    }

    // Default constructor
    Complaint() {
        complaintId = "";
        studentId = "";
        roomNumber = "";
        category = "";
        description = "";
        priority = "";
        status = "Pending";
        assignedStaff = "Unassigned";
        resolutionNotes = "None";
        valid = false;
    }

    // Parameterized constructor for creating a new complaint
    Complaint(const std::string& complaintId,
              const std::string& studentId,
              const std::string& roomNumber,
              const std::string& category,
              const std::string& description) {
        if (!isValidCategory(category)) {
            std::cout << "Invalid complaint category '" << category
                      << "'. Allowed: Electrical, Plumbing, Furniture, Cleaning. Complaint rejected.\n";
            this->complaintId = "";
            this->studentId = "";
            this->roomNumber = "";
            this->category = "";
            this->description = "";
            this->priority = "";
            this->status = "Pending";
            this->assignedStaff = "Unassigned";
            this->resolutionNotes = "None";
            this->valid = false;
            return;
        }

        this->complaintId = complaintId;
        this->studentId = studentId;
        this->roomNumber = roomNumber;
        this->category = category;
        this->description = description;
        this->priority = assignPriorityByCategory(category);
        this->status = "Pending";
        this->assignedStaff = "Unassigned";
        this->resolutionNotes = "None";
        this->valid = true;
    }

    bool isValid() const { return valid; }

    // Getters
    std::string getComplaintId() const { return complaintId; }
    std::string getStudentId() const { return studentId; }
    std::string getRoomNumber() const { return roomNumber; }
    std::string getCategory() const { return category; }
    std::string getDescription() const { return description; }
    std::string getPriority() const { return priority; }
    std::string getStatus() const { return status; }
    std::string getAssignedStaff() const { return assignedStaff; }
    std::string getResolutionNotes() const { return resolutionNotes; }

    // Setters with validation for priority and status
    bool setPriority(const std::string& priority) {
        if (!valid) {
            std::cout << "Cannot update priority of an invalid complaint.\n";
            return false;
        }
        if (!isValidPriority(priority)) {
            std::cout << "Invalid priority '" << priority
                      << "'. Allowed values: P1, P2, P3, P4.\n";
            return false;
        }
        this->priority = priority; // Allows Warden to update priority if needed
        return true;
    }

    bool setStatus(const std::string& status) {
        if (!valid) {
            std::cout << "Cannot update status of an invalid complaint.\n";
            return false;
        }
        if (!isValidStatus(status)) {
            std::cout << "Invalid status '" << status
                      << "'. Allowed values: Pending, Assigned, In Progress, Resolved.\n";
            return false;
        }
        this->status = status;
        return true;
    }

    void setAssignedStaff(const std::string& assignedStaff) {
        if (!valid) {
            return;
        }
        this->assignedStaff = assignedStaff;
    }

    void setResolutionNotes(const std::string& resolutionNotes) {
        if (!valid) {
            return;
        }
        this->resolutionNotes = resolutionNotes;
    }

    // Prints all complaint details clearly
    void displayComplaint() const {
        if (!valid) {
            std::cout << "Complaint is invalid/rejected.\n";
            return;
        }
        std::cout << "Complaint ID     : " << complaintId << "\n";
        std::cout << "Student ID       : " << studentId << "\n";
        std::cout << "Room Number      : " << roomNumber << "\n";
        std::cout << "Category         : " << category << "\n";
        std::cout << "Description      : " << description << "\n";
        std::cout << "Priority         : " << priority << "\n";
        std::cout << "Status           : " << status << "\n";
        std::cout << "Assigned Staff   : " << assignedStaff << "\n";
        std::cout << "Resolution Notes : " << resolutionNotes << "\n";
    }
};

#endif
