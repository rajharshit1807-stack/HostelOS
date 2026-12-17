#ifndef ANALYTICS_MANAGER_H
#define ANALYTICS_MANAGER_H

#include <ctime>
#include <string>
#include "managers/AuthManager.h"
#include "managers/ComplaintManager.h"
#include "managers/LeaveManager.h"
#include "managers/MessManager.h"
#include "managers/RoomManager.h"
#include "models/AnalyticsModels.h"

/*
 * Read-only operational analytics and reporting engine (PRD v2.0 REPORT).
 * Computes metrics dynamically from authoritative manager records with zero data duplication,
 * safe division-by-zero / N/A semantics, structured DTO results (no premature JSON serialization),
 * and spreadsheet formula-safe CSV exports.
 */
class AnalyticsManager {
private:
    static std::string normalizeLower(const std::string& text);
    static bool matchesBlockFilter(const std::string& roomSnapshot, const std::string& blockFilter);

public:
    AnalyticsManager() = default;

    ComplaintAnalytics computeComplaintAnalytics(const ComplaintManager& complaintManager,
                                                 std::time_t now = std::time(nullptr),
                                                 std::time_t fromAt = 0,
                                                 std::time_t toAt = 0,
                                                 const std::string& categoryFilter = "",
                                                 const std::string& priorityFilter = "",
                                                 const std::string& blockFilter = "") const;

    RoomAnalytics computeRoomAnalytics(const RoomManager& roomManager,
                                       std::time_t now = std::time(nullptr)) const;

    MessAnalytics computeMessAnalytics(const MessManager& messManager,
                                       const RoomManager& roomManager,
                                       const LeaveManager& leaveManager,
                                       const std::string& fromDate,
                                       const std::string& toDate,
                                       std::time_t now = std::time(nullptr)) const;

    LeaveAnalytics computeLeaveAnalytics(const LeaveManager& leaveManager,
                                         std::time_t now = std::time(nullptr),
                                         std::time_t fromAt = 0,
                                         std::time_t toAt = 0) const;

    HostelOverview computeHostelOverview(const AuthManager& authManager,
                                         const ComplaintManager& complaintManager,
                                         const RoomManager& roomManager,
                                         const MessManager& messManager,
                                         const LeaveManager& leaveManager,
                                         std::time_t now = std::time(nullptr)) const;

    // Formula-injection-safe CSV exports via CsvUtils::serializeExportRow
    std::string exportHostelOverviewCsv(const HostelOverview& overview) const;
    std::string exportComplaintAnalyticsCsv(const ComplaintAnalytics& stats) const;
    std::string exportRoomAnalyticsCsv(const RoomAnalytics& stats) const;
    std::string exportMessAnalyticsCsv(const MessAnalytics& stats) const;
    std::string exportLeaveAnalyticsCsv(const LeaveAnalytics& stats) const;
};

#endif
