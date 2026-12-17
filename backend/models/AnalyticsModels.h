#ifndef ANALYTICS_MODELS_H
#define ANALYTICS_MODELS_H

#include <ctime>
#include <string>
#include <vector>

struct CategoryCountMetric {
    std::string category;
    int count = 0;
};

struct ComplaintAnalytics {
    std::time_t generatedAt = 0;
    std::time_t fromAt = 0;
    std::time_t toAt = 0;
    std::string categoryFilter;
    std::string priorityFilter;
    std::string blockFilter;

    int totalComplaints = 0;
    int pendingComplaints = 0;
    int inProgressComplaints = 0;
    int resolvedComplaints = 0;
    int escalatedOverdueComplaints = 0;

    int p1Count = 0;
    int p2Count = 0;
    int p3Count = 0;
    int p4Count = 0;

    std::vector<CategoryCountMetric> categoryBreakdown; // Sorted descending by count

    bool hasResolutionRate = false;
    double resolutionRatePercent = 0.0;

    int reliableResolvedCount = 0;
    bool hasMeanResolutionMinutes = false;
    double meanResolutionMinutes = 0.0;

    bool hasOnTimeResolutionRate = false;
    double onTimeResolutionRatePercent = 0.0;
};

struct RoomAnalytics {
    std::time_t generatedAt = 0;
    int totalBlocks = 0;
    int activeBlocks = 0;
    int totalRooms = 0;
    int activeRooms = 0;
    int inactiveRooms = 0;

    int totalActiveCapacity = 0;
    int occupiedBeds = 0;
    int availableBeds = 0;

    int fullyOccupiedRooms = 0;
    int partiallyOccupiedRooms = 0;
    int vacantRooms = 0;

    bool hasOccupancyRate = false;
    double occupancyRatePercent = 0.0;
};

struct MealAnalyticsRow {
    std::string mealDate;
    std::string meal;
    bool enabled = false;
    bool finalized = false;
    // Distinguishes finalized vs live estimated planned demand (never fabricated actual consumption)
    std::string demandBasis = "Live Estimated Planned Demand";

    int eligibleResidents = 0;
    int expectedAttending = 0;
    int manualOptOuts = 0;
    int leaveExclusions = 0;
    int bothExcluded = 0;
    int totalExcluded = 0;

    bool hasParticipationRate = false;
    double participationRatePercent = 0.0;
};

struct MessAnalytics {
    std::time_t generatedAt = 0;
    std::string fromDate;
    std::string toDate;
    std::vector<MealAnalyticsRow> mealRows;
};

struct LeaveAnalytics {
    std::time_t generatedAt = 0;
    std::time_t fromAt = 0;
    std::time_t toAt = 0;

    int totalRequests = 0;
    int pendingRequests = 0;
    int approvedRequests = 0;
    int rejectedRequests = 0;
    int cancelledRequests = 0;

    int currentlyOnApprovedLeave = 0; // Approved & departureAt <= now < returnAt
    int upcomingApprovedLeaves = 0;   // Approved & departureAt > now
};

struct HostelOverview {
    std::time_t generatedAt = 0;

    int totalApprovedActiveStudents = 0;
    int pendingStudentRegistrations = 0;

    int totalActiveBedCapacity = 0;
    int occupiedBeds = 0;
    int availableBeds = 0;
    bool hasOccupancyRate = false;
    double occupancyRatePercent = 0.0;

    int totalComplaints = 0;
    int pendingComplaints = 0;
    int criticalActiveComplaints = 0; // P1 Pending or In Progress
    int escalatedComplaints = 0;

    std::string messSummaryDate;
    int messEligibleResidents = 0;
    int messEstimatedMealsTotal = 0; // Planned demand total across today's enabled meals
    bool hasMessParticipationRate = false;
    double messParticipationRatePercent = 0.0;

    int pendingLeaveRequests = 0;
    int studentsCurrentlyOnLeave = 0;
};

#endif
