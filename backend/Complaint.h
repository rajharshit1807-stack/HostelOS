#ifndef COMPLAINT_H
#define COMPLAINT_H

#include <cctype>
#include <ctime>
#include <iostream>
#include <string>

// Represents a single hostel complaint with rule-based priority, lifecycle, and SLA tracking
class Complaint {
private:
    std::string complaintId;
    std::string studentId;
    std::string roomNumber;       // Snapshot of room at complaint submission
    std::string category;
    std::string issue;            // Specific problem type (e.g., "Short circuit", "Faulty tubelight")
    std::string description;
    std::string priority;
    std::string status;           // Pending, In Progress, Resolved
    std::string resolutionNotes;
    std::string priorityChangeReason;
    bool safetyHazard;
    bool needsWardenReview;
    bool valid;

    std::time_t createdAt;
    std::time_t deadlineAt;
    std::time_t startedAt;
    std::time_t resolvedAt;
    std::time_t updatedAt;

    // Simple rule entry mapping (category + specific issue) -> priority + hazard flag
    struct PriorityRule {
        const char* category;
        const char* issue;
        const char* priority;
        bool isHazardRule;
    };

    static bool isBlank(const std::string& text) {
        for (char ch : text) {
            if (!std::isspace(static_cast<unsigned char>(ch))) {
                return false;
            }
        }
        return true;
    }

    // Trims outer spaces and converts text to lowercase for reliable rule matching
    static std::string normalizeText(const std::string& text) {
        std::size_t start = 0;
        while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
            ++start;
        }
        std::size_t end = text.size();
        while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
            --end;
        }
        std::string result;
        for (std::size_t i = start; i < end; ++i) {
            result += static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
        }
        return result;
    }

    // Formats a time_t timestamp into readable local date/time text
    static std::string formatTimestamp(std::time_t timestamp) {
        if (timestamp == 0) {
            return "N/A";
        }
        std::tm* timeInfo = std::localtime(&timestamp);
        if (timeInfo == nullptr) {
            return "N/A";
        }
        char buffer[32];
        if (std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", timeInfo) == 0) {
            return "N/A";
        }
        return std::string(buffer);
    }

    // Rule-based priority lookup using category + specific issue (+ safety hazard detection)
    std::string determinePriorityFromRules(const std::string& cat,
                                           const std::string& specificIssue,
                                           bool& isHazardFlag,
                                           bool& flaggedForReview) const {
        static const PriorityRule rules[] = {
            // Electrical
            {"Electrical", "Short circuit", "P1", true},
            {"Electrical", "Exposed live wire", "P1", true},
            {"Electrical", "Short circuit/exposed live wire", "P1", true},
            {"Electrical", "Complete room power failure", "P2", false},
            {"Electrical", "Faulty tubelight", "P3", false},

            // Plumbing
            {"Plumbing",   "Severe flooding", "P1", true},
            {"Plumbing",   "Water supply unavailable", "P2", false},
            {"Plumbing",   "Overflowing toilet", "P2", false},
            {"Plumbing",   "Water supply unavailable/overflowing toilet", "P2", false},
            {"Plumbing",   "Leaking tap", "P3", false},

            // Furniture
            {"Furniture",  "Broken bed", "P2", false},
            {"Furniture",  "Unsafe or unstable bed", "P2", false},
            {"Furniture",  "Unsafe bed", "P2", false},
            {"Furniture",  "Collapsed bed", "P2", false},
            {"Furniture",  "Unsafe/collapsed bed", "P2", false},
            {"Furniture",  "Broken room door", "P2", false},
            {"Furniture",  "Faulty door lock", "P2", false},
            {"Furniture",  "Damaged mattress", "P3", false},
            {"Furniture",  "Broken study table", "P3", false},
            {"Furniture",  "Broken chair", "P3", false},
            {"Furniture",  "Damaged door handle", "P3", false},
            {"Furniture",  "Broken cupboard or wardrobe", "P3", false},
            {"Furniture",  "Damaged cupboard lock", "P3", false},
            {"Furniture",  "Termite infestation in furniture", "P3", false},
            {"Furniture",  "Broken drawer", "P4", false},
            {"Furniture",  "Jammed drawer", "P4", false},
            {"Furniture",  "Loose drawer handle", "P4", false},
            {"Furniture",  "Damaged shelves", "P4", false},
            {"Furniture",  "Broken cupboard hinges", "P4", false},

            // Cleaning (hostel sanitation & hygiene)
            {"Cleaning",   "Dirty bathroom", "P3", false},
            {"Cleaning",   "Unpleasant odour", "P3", false},
            {"Cleaning",   "Pest or insect infestation", "P3", false},
            {"Cleaning",   "Unclean common area", "P4", false},
            {"Cleaning",   "Overflowing dustbin", "P4", false},
            {"Cleaning",   "Garbage not collected", "P4", false},
            {"Cleaning",   "Routine room cleaning", "P4", false}
        };

        flaggedForReview = false;

        std::string normCat = normalizeText(cat);
        std::string normIssue = normalizeText(specificIssue);

        for (const PriorityRule& rule : rules) {
            if (normalizeText(rule.category) == normCat &&
                normalizeText(rule.issue) == normIssue) {
                // Emergency safety hazard status is determined strictly by backend rules
                if (rule.isHazardRule) {
                    isHazardFlag = true;
                    return "P1";
                }
                return std::string(rule.priority);
            }
        }

        // Unknown/other issues inside a valid category get provisional P3 and warden review flag
        flaggedForReview = true;
        return "P3";
    }

public:
    static bool isRemovedIssue(const std::string& issueText) {
        return normalizeText(issueText) == "hazardous waste";
    }

    // Validation helpers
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
               status == "In Progress" ||
               status == "Resolved";
    }

    static int getPriorityRank(const std::string& priority) {
        if (priority == "P1") return 1;
        if (priority == "P2") return 2;
        if (priority == "P3") return 3;
        if (priority == "P4") return 4;
        return 99;
    }

    // Numeric-aware comparison so CMP-9999 < CMP-10000 (returns true if idA < idB)
    static bool compareIds(const std::string& idA, const std::string& idB) {
        const std::string prefix = "CMP-";
        auto parseNum = [&](const std::string& id, long long& outNum) -> bool {
            if (id.size() <= prefix.size() || id.compare(0, prefix.size(), prefix) != 0) {
                return false;
            }
            long long val = 0;
            for (std::size_t i = prefix.size(); i < id.size(); ++i) {
                unsigned char ch = static_cast<unsigned char>(id[i]);
                if (!std::isdigit(ch)) {
                    return false;
                }
                if (val > 1000000000000LL) {
                    return false;
                }
                val = val * 10 + (ch - '0');
            }
            outNum = val;
            return true;
        };

        long long numA = 0, numB = 0;
        if (parseNum(idA, numA) && parseNum(idB, numB)) {
            if (numA != numB) {
                return numA < numB;
            }
        }
        return idA < idB;
    }

    // PRD CMP-03 resolution targets in seconds (measured from submission)
    static long long getTargetSeconds(const std::string& priority) {
        if (priority == "P1") {
            return 1LL * 3600;   // 1 hour
        } else if (priority == "P2") {
            return 4LL * 3600;   // 4 hours
        } else if (priority == "P3") {
            return 24LL * 3600;  // 24 hours
        } else if (priority == "P4") {
            return 24LL * 3600;  // 24 hours
        }
        return 0;
    }

    // Default constructor
    Complaint() {
        complaintId = "";
        studentId = "";
        roomNumber = "";
        category = "";
        issue = "";
        description = "";
        priority = "";
        status = "";
        resolutionNotes = "";
        priorityChangeReason = "";
        safetyHazard = false;
        needsWardenReview = false;
        valid = false;
        createdAt = 0;
        deadlineAt = 0;
        startedAt = 0;
        resolvedAt = 0;
        updatedAt = 0;
    }

    // Parameterized constructor with injectable submission timestamp for testing
    Complaint(const std::string& complaintId,
              const std::string& studentId,
              const std::string& roomNumber,
              const std::string& category,
              const std::string& issue,
              const std::string& description,
              std::time_t submittedAt = std::time(nullptr)) {
        if (isBlank(complaintId) || isBlank(studentId) || isBlank(roomNumber) ||
            isBlank(issue) || isBlank(description) || !isValidCategory(category) ||
            isRemovedIssue(issue) || submittedAt <= 0) {
            std::cout << "Error: Complaint rejected. IDs, room, valid category "
                      << "(Electrical/Plumbing/Furniture/Cleaning), issue type, description, "
                      << "and valid submission timestamp are required.\n";
            this->complaintId = "";
            this->studentId = "";
            this->roomNumber = "";
            this->category = "";
            this->issue = "";
            this->description = "";
            this->priority = "";
            this->status = "";
            this->resolutionNotes = "";
            this->priorityChangeReason = "";
            this->safetyHazard = false;
            this->needsWardenReview = false;
            this->valid = false;
            this->createdAt = 0;
            this->deadlineAt = 0;
            this->startedAt = 0;
            this->resolvedAt = 0;
            this->updatedAt = 0;
            return;
        }

        this->complaintId = complaintId;
        this->studentId = studentId;
        this->roomNumber = roomNumber;
        this->category = category;
        this->issue = issue;
        this->description = description;
        this->safetyHazard = false;
        this->needsWardenReview = false;
        this->priority = determinePriorityFromRules(
            category, issue, this->safetyHazard, this->needsWardenReview);
        this->status = "Pending";
        this->resolutionNotes = "None";
        this->priorityChangeReason = "";
        this->valid = true;

        this->createdAt = submittedAt;
        this->deadlineAt = submittedAt + getTargetSeconds(this->priority);
        this->startedAt = 0;
        this->resolvedAt = 0;
        this->updatedAt = submittedAt;
    }

    // Reconstructs and validates a persisted complaint loaded from CSV storage
    static Complaint restoreFromRecord(const std::string& complaintId,
                                       const std::string& studentId,
                                       const std::string& roomNumber,
                                       const std::string& category,
                                       const std::string& issue,
                                       const std::string& description,
                                       const std::string& priority,
                                       const std::string& status,
                                       bool isSafetyHazard,
                                       bool needsReview,
                                       std::time_t createdAt,
                                       std::time_t deadlineAt,
                                       std::time_t startedAt,
                                       std::time_t resolvedAt,
                                       std::time_t updatedAt,
                                       const std::string& resolutionNotes,
                                       const std::string& priorityChangeReason = "") {
        Complaint c;
        if (isBlank(complaintId) || isBlank(studentId) || isBlank(roomNumber) ||
            isBlank(issue) || isBlank(description) ||
            !isValidCategory(category) || !isValidPriority(priority) || !isValidStatus(status)) {
            return c; // valid remains false
        }
        if (createdAt <= 0 || deadlineAt < createdAt || updatedAt < createdAt) {
            return c;
        }
        if (isSafetyHazard && priority != "P1") {
            return c;
        }
        if (status == "Pending" && (startedAt != 0 || resolvedAt != 0)) {
            return c;
        }
        if (status == "In Progress" && (startedAt < createdAt || resolvedAt != 0)) {
            return c;
        }
        if (status == "Resolved" && (startedAt < createdAt || resolvedAt < startedAt || isBlank(resolutionNotes))) {
            return c;
        }

        c.complaintId = complaintId;
        c.studentId = studentId;
        c.roomNumber = roomNumber;
        c.category = category;
        c.issue = issue;
        c.description = description;
        c.priority = priority;
        c.status = status;
        c.safetyHazard = isSafetyHazard;
        c.needsWardenReview = needsReview;
        c.createdAt = createdAt;
        c.deadlineAt = deadlineAt;
        c.startedAt = startedAt;
        c.resolvedAt = resolvedAt;
        c.updatedAt = updatedAt;
        c.resolutionNotes = resolutionNotes.empty() ? "None" : resolutionNotes;
        c.priorityChangeReason = priorityChangeReason;
        c.valid = true;
        return c;
    }

    // Restores priority override reason from complaint_history.csv during startup load
    void restorePriorityChangeReason(const std::string& reason) {
        if (valid && !isBlank(reason)) {
            priorityChangeReason = reason;
        }
    }

    bool isValid() const { return valid; }

    // Getters
    std::string getComplaintId() const { return complaintId; }
    std::string getStudentId() const { return studentId; }
    std::string getRoomNumber() const { return roomNumber; }
    std::string getCategory() const { return category; }
    std::string getIssue() const { return issue; }
    std::string getDescription() const { return description; }
    std::string getPriority() const { return priority; }
    std::string getStatus() const { return status; }
    std::string getResolutionNotes() const { return resolutionNotes; }
    std::string getPriorityChangeReason() const { return priorityChangeReason; }
    bool isSafetyHazard() const { return safetyHazard; }
    bool getNeedsWardenReview() const { return needsWardenReview; }

    std::time_t getCreatedAt() const { return createdAt; }
    std::time_t getDeadlineAt() const { return deadlineAt; }
    std::time_t getStartedAt() const { return startedAt; }
    std::time_t getResolvedAt() const { return resolvedAt; }
    std::time_t getUpdatedAt() const { return updatedAt; }

    // 75% warning timestamp (45m for P1, 3h for P2, 18h for P3/P4)
    std::time_t getWarningAt() const {
        if (!valid) {
            return 0;
        }
        return createdAt + (getTargetSeconds(priority) * 3) / 4;
    }

    // Returns true when active complaint has reached 75% of target but is not yet overdue
    bool isApproachingDeadline(std::time_t now = std::time(nullptr)) const {
        if (!valid || status == "Resolved") {
            return false;
        }
        return now >= getWarningAt() && now < deadlineAt;
    }

    // Returns true when unresolved complaint has reached/passed its 100% deadline
    bool isEscalated(std::time_t now = std::time(nullptr)) const {
        if (!valid || status == "Resolved") {
            return false; // Resolved complaints stop escalating
        }
        return now >= deadlineAt;
    }

    // Preserves whether deadline was missed even after resolution
    bool wasDeadlineMissed() const {
        if (!valid || status != "Resolved") {
            return false;
        }
        return resolvedAt > deadlineAt;
    }

    // Returns actual resolution duration in seconds (-1 if not resolved)
    long long getResolutionDurationSeconds() const {
        if (!valid || status != "Resolved") {
            return -1;
        }
        return static_cast<long long>(resolvedAt - createdAt);
    }

    // Returns overdue seconds (> 0 if past deadline, else 0)
    long long getOverdueSeconds(std::time_t now = std::time(nullptr)) const {
        if (!valid) {
            return 0;
        }
        if (status == "Resolved") {
            return (resolvedAt > deadlineAt) ? static_cast<long long>(resolvedAt - deadlineAt) : 0;
        }
        return (now > deadlineAt) ? static_cast<long long>(now - deadlineAt) : 0;
    }

    std::string getDeadlineState(std::time_t now = std::time(nullptr)) const {
        if (!valid) {
            return "Invalid";
        }
        if (status == "Resolved") {
            return wasDeadlineMissed() ? "Resolved (Missed Deadline)" : "Resolved (On Time)";
        }
        if (isEscalated(now)) {
            return "ESCALATED (Overdue)";
        }
        if (isApproachingDeadline(now)) {
            return "WARNING (75% Target Reached)";
        }
        return "On Track";
    }

    // Warden manual priority override: recalculates deadline from original submission time
    bool setPriority(const std::string& newPriority,
                     const std::string& reason,
                     std::time_t now = std::time(nullptr)) {
        if (!valid) {
            std::cout << "Error: Cannot update priority of an invalid complaint.\n";
            return false;
        }
        if (status == "Resolved") {
            std::cout << "Error: Cannot change priority after a complaint has been resolved.\n";
            return false;
        }
        if (safetyHazard && newPriority != "P1") {
            std::cout << "Error: Complaints marked as active safety hazards must remain P1.\n";
            return false;
        }
        if (!isValidPriority(newPriority)) {
            std::cout << "Error: Invalid priority '" << newPriority
                      << "'. Allowed values: P1, P2, P3, P4.\n";
            return false;
        }
        if (isBlank(reason)) {
            std::cout << "Error: A meaningful, non-empty reason is required when overriding priority.\n";
            return false;
        }
        if (now <= 0 || now < createdAt || now < updatedAt) {
            std::cout << "Error: Update timestamp cannot be invalid or earlier than creation/last update time.\n";
            return false;
        }

        this->priority = newPriority;
        this->deadlineAt = this->createdAt + getTargetSeconds(newPriority);
        this->updatedAt = now;
        this->needsWardenReview = false;
        this->priorityChangeReason = reason;
        return true;
    }

    // Enforces strict lifecycle: Pending -> In Progress -> Resolved
    bool updateStatus(const std::string& newStatus,
                      const std::string& notes = "",
                      std::time_t now = std::time(nullptr)) {
        if (!valid) {
            std::cout << "Error: Cannot update status of an invalid complaint.\n";
            return false;
        }
        if (!isValidStatus(newStatus)) {
            std::cout << "Error: Invalid status '" << newStatus
                      << "'. Allowed values: Pending, In Progress, Resolved.\n";
            return false;
        }
        if (now <= 0 || now < createdAt || now < updatedAt) {
            std::cout << "Error: Update timestamp cannot be invalid or earlier than creation/last update time.\n";
            return false;
        }

        if (status == "Pending" && newStatus == "In Progress") {
            status = "In Progress";
            startedAt = now;
            updatedAt = now;
            return true;
        }

        if (status == "In Progress" && newStatus == "Resolved") {
            if (isBlank(notes)) {
                std::cout << "Error: Resolution notes are required to mark a complaint as Resolved.\n";
                return false;
            }
            status = "Resolved";
            resolutionNotes = notes;
            resolvedAt = now;
            updatedAt = now;
            return true;
        }

        std::cout << "Error: Invalid status transition from '" << status
                  << "' to '" << newStatus << "'.\n";
        return false;
    }

    // Audited undo only: reverts In Progress -> Pending (never reopens Resolved complaints)
    bool revertToPendingForUndo(std::time_t now = std::time(nullptr)) {
        if (!valid || status != "In Progress") {
            return false;
        }
        if (now <= 0 || now < createdAt || now < updatedAt) {
            return false;
        }
        status = "Pending";
        startedAt = 0;
        updatedAt = now;
        return true;
    }

    // Prints full complaint details including timestamps and SLA status
    void displayComplaint(std::time_t now = std::time(nullptr)) const {
        if (!valid) {
            std::cout << "Complaint is invalid/rejected.\n";
            return;
        }
        std::cout << "Complaint ID     : " << complaintId << "\n";
        std::cout << "Student ID       : " << studentId << "\n";
        std::cout << "Room Snapshot    : " << roomNumber << "\n";
        std::cout << "Category         : " << category << "\n";
        std::cout << "Specific Issue   : " << issue << "\n";
        std::cout << "Description      : " << description << "\n";
        std::cout << "Priority         : " << priority
                  << (needsWardenReview ? " (Provisional - Needs Warden Review)" : "") << "\n";
        std::cout << "Status           : " << status << "\n";
        std::cout << "SLA State        : " << getDeadlineState(now) << "\n";
        std::cout << "Created At       : " << formatTimestamp(createdAt) << "\n";
        std::cout << "Warning At (75%) : " << formatTimestamp(getWarningAt()) << "\n";
        std::cout << "Deadline At      : " << formatTimestamp(deadlineAt) << "\n";
        std::cout << "Started At       : " << formatTimestamp(startedAt) << "\n";
        std::cout << "Resolved At      : " << formatTimestamp(resolvedAt) << "\n";
        std::cout << "Last Updated     : " << formatTimestamp(updatedAt) << "\n";
        std::cout << "Resolution Notes : " << resolutionNotes << "\n";
        if (!priorityChangeReason.empty()) {
            std::cout << "Priority Override: " << priorityChangeReason << "\n";
        }
        if (safetyHazard || priority == "P1") {
            std::cout << "[Safety Notice] Immediate safety risk detected. Stay away from the affected area and contact your hostel warden or campus emergency services immediately.\n";
        }
    }
};

#endif
