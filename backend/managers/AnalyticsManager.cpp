#include "managers/AnalyticsManager.h"
#include "storage/CsvUtils.h"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>
#include <unordered_map>

namespace {

std::string formatPercentOrNa(bool hasValue, double value) {
    if (!hasValue) {
        return "N/A";
    }
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << value;
    return oss.str();
}

} // namespace

std::string AnalyticsManager::normalizeLower(const std::string& text) {
    std::size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    std::string res;
    for (std::size_t i = start; i < end; ++i) {
        res += static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    }
    return res;
}

bool AnalyticsManager::matchesBlockFilter(const std::string& roomSnapshot,
                                            const std::string& blockFilter) {
    if (blockFilter.empty()) {
        return true;
    }
    const std::string normFilter = normalizeLower(blockFilter);
    std::size_t sep = roomSnapshot.find(" - ");
    std::string blockPart = (sep == std::string::npos) ? roomSnapshot : roomSnapshot.substr(0, sep);
    return normalizeLower(blockPart) == normFilter || normalizeLower(roomSnapshot) == normFilter;
}

ComplaintAnalytics AnalyticsManager::computeComplaintAnalytics(
    const ComplaintManager& complaintManager,
    std::time_t now,
    std::time_t fromAt,
    std::time_t toAt,
    const std::string& categoryFilter,
    const std::string& priorityFilter,
    const std::string& blockFilter) const {
    ComplaintAnalytics stats;
    stats.generatedAt = now;
    stats.fromAt = fromAt;
    stats.toAt = toAt;
    stats.categoryFilter = categoryFilter;
    stats.priorityFilter = priorityFilter;
    stats.blockFilter = blockFilter;

    if (!complaintManager.isInitialized()) {
        return stats;
    }

    const std::vector<Complaint> all = complaintManager.getAllComplaints();
    std::unordered_map<std::string, int> catMap;
    double totalResolutionSeconds = 0.0;
    int onTimeCount = 0;

    for (const Complaint& c : all) {
        if (!c.isValid()) continue;
        if (fromAt > 0 && c.getCreatedAt() < fromAt) continue;
        if (toAt > 0 && c.getCreatedAt() > toAt) continue;
        if (!categoryFilter.empty() && c.getCategory() != categoryFilter) continue;
        if (!priorityFilter.empty() && c.getPriority() != priorityFilter) continue;
        if (!matchesBlockFilter(c.getRoomNumber(), blockFilter)) continue;

        ++stats.totalComplaints;
        if (c.getStatus() == "Pending") {
            ++stats.pendingComplaints;
        } else if (c.getStatus() == "In Progress") {
            ++stats.inProgressComplaints;
        } else if (c.getStatus() == "Resolved") {
            ++stats.resolvedComplaints;
            if (c.getCreatedAt() > 0 && c.getResolvedAt() >= c.getCreatedAt()) {
                ++stats.reliableResolvedCount;
                totalResolutionSeconds += static_cast<double>(c.getResolvedAt() - c.getCreatedAt());
                if (c.getDeadlineAt() > 0 && c.getResolvedAt() <= c.getDeadlineAt()) {
                    ++onTimeCount;
                }
            }
        }

        if (now > 0 && c.isEscalated(now)) {
            ++stats.escalatedOverdueComplaints;
        }

        if (c.getPriority() == "P1") ++stats.p1Count;
        else if (c.getPriority() == "P2") ++stats.p2Count;
        else if (c.getPriority() == "P3") ++stats.p3Count;
        else if (c.getPriority() == "P4") ++stats.p4Count;

        catMap[c.getCategory()] += 1;
    }

    for (const auto& kv : catMap) {
        stats.categoryBreakdown.push_back({kv.first, kv.second});
    }
    std::sort(stats.categoryBreakdown.begin(), stats.categoryBreakdown.end(),
              [](const CategoryCountMetric& a, const CategoryCountMetric& b) {
                  if (a.count != b.count) return a.count > b.count;
                  return a.category < b.category;
              });

    if (stats.totalComplaints > 0) {
        stats.hasResolutionRate = true;
        stats.resolutionRatePercent =
            (static_cast<double>(stats.resolvedComplaints) * 100.0) /
            static_cast<double>(stats.totalComplaints);
    }

    if (stats.reliableResolvedCount > 0) {
        stats.hasMeanResolutionMinutes = true;
        stats.meanResolutionMinutes =
            (totalResolutionSeconds / 60.0) / static_cast<double>(stats.reliableResolvedCount);
        stats.hasOnTimeResolutionRate = true;
        stats.onTimeResolutionRatePercent =
            (static_cast<double>(onTimeCount) * 100.0) /
            static_cast<double>(stats.reliableResolvedCount);
    }

    return stats;
}

RoomAnalytics AnalyticsManager::computeRoomAnalytics(const RoomManager& roomManager,
                                                     std::time_t now) const {
    RoomAnalytics stats;
    stats.generatedAt = now;
    if (!roomManager.isInitialized()) {
        return stats;
    }

    const std::vector<HostelBlock> blocks = roomManager.getAllBlocks();
    std::unordered_map<std::string, bool> blockActiveMap;
    stats.totalBlocks = static_cast<int>(blocks.size());
    for (const HostelBlock& b : blocks) {
        blockActiveMap[b.getBlockId()] = b.isActive();
        if (b.isActive()) {
            ++stats.activeBlocks;
        }
    }

    const std::vector<Room> rooms = roomManager.getAllRoomsForWarden();
    stats.totalRooms = static_cast<int>(rooms.size());

    for (const Room& r : rooms) {
        const bool blkActive = (blockActiveMap.count(r.getBlockId()) > 0 && blockActiveMap[r.getBlockId()]);
        if (r.isActive() && blkActive) {
            ++stats.activeRooms;
            const int cap = r.getCapacity();
            const int occ = r.getOccupiedCount();
            stats.totalActiveCapacity += cap;
            stats.occupiedBeds += occ;
            if (occ >= cap) {
                ++stats.fullyOccupiedRooms;
            } else if (occ > 0) {
                ++stats.partiallyOccupiedRooms;
            } else {
                ++stats.vacantRooms;
            }
        } else {
            ++stats.inactiveRooms;
        }
    }

    stats.availableBeds = std::max(0, stats.totalActiveCapacity - stats.occupiedBeds);
    if (stats.totalActiveCapacity > 0) {
        stats.hasOccupancyRate = true;
        stats.occupancyRatePercent =
            (static_cast<double>(stats.occupiedBeds) * 100.0) /
            static_cast<double>(stats.totalActiveCapacity);
    }
    return stats;
}

MessAnalytics AnalyticsManager::computeMessAnalytics(const MessManager& messManager,
                                                     const RoomManager& roomManager,
                                                     const LeaveManager& leaveManager,
                                                     const std::string& fromDate,
                                                     const std::string& toDate,
                                                     std::time_t now) const {
    MessAnalytics stats;
    stats.generatedAt = now;
    stats.fromDate = fromDate;
    stats.toDate = toDate;

    if (!messManager.isInitialized() || !roomManager.isInitialized() || !leaveManager.isInitialized()) {
        return stats;
    }
    if (!CsvUtils::isValidDateString(fromDate) || !CsvUtils::isValidDateString(toDate) || fromDate > toDate) {
        return stats;
    }

    const std::vector<std::string> meals = {"Breakfast", "Lunch", "Dinner"};
    int guardDays = 0;
    for (std::string d = fromDate; d <= toDate && guardDays < 366; d = CsvUtils::addDaysToDate(d, 1), ++guardDays) {
        for (const std::string& m : meals) {
            MealDemandSummary summary;
            std::string err;
            if (!messManager.getMealDemandSummary(d, m, roomManager, leaveManager, summary, err, now)) {
                continue;
            }
            MealAnalyticsRow row;
            row.mealDate = d;
            row.meal = m;
            row.enabled = summary.enabled;
            row.finalized = summary.finalized;
            row.demandBasis = summary.finalized
                                  ? "Finalized Planned Demand"
                                  : "Live Estimated Planned Demand";
            row.eligibleResidents = summary.eligibleResidents;
            row.expectedAttending = summary.expectedCount;
            row.manualOptOuts = summary.manualOptOuts;
            row.leaveExclusions = summary.leaveExclusions;
            row.bothExcluded = summary.bothExcluded;
            row.totalExcluded = summary.totalExcluded;
            if (row.enabled && row.eligibleResidents > 0) {
                row.hasParticipationRate = true;
                row.participationRatePercent =
                    (static_cast<double>(row.expectedAttending) * 100.0) /
                    static_cast<double>(row.eligibleResidents);
            }
            stats.mealRows.push_back(row);
        }
    }
    return stats;
}

LeaveAnalytics AnalyticsManager::computeLeaveAnalytics(const LeaveManager& leaveManager,
                                                       std::time_t now,
                                                       std::time_t fromAt,
                                                       std::time_t toAt) const {
    LeaveAnalytics stats;
    stats.generatedAt = now;
    stats.fromAt = fromAt;
    stats.toAt = toAt;
    if (!leaveManager.isInitialized()) {
        return stats;
    }

    const std::vector<LeaveRequest> all = leaveManager.getAllLeaves();
    for (const LeaveRequest& req : all) {
        if (!req.isValid()) continue;
        if (fromAt > 0 && req.getCreatedAt() < fromAt) continue;
        if (toAt > 0 && req.getCreatedAt() > toAt) continue;

        ++stats.totalRequests;
        if (req.getStatus() == "Pending") {
            ++stats.pendingRequests;
        } else if (req.getStatus() == "Approved") {
            ++stats.approvedRequests;
            if (now > 0) {
                if (req.isScheduledActive(now)) {
                    ++stats.currentlyOnApprovedLeave;
                } else if (req.getDepartureAt() > now) {
                    ++stats.upcomingApprovedLeaves;
                }
            }
        } else if (req.getStatus() == "Rejected") {
            ++stats.rejectedRequests;
        } else if (req.getStatus() == "Cancelled") {
            ++stats.cancelledRequests;
        }
    }
    return stats;
}

HostelOverview AnalyticsManager::computeHostelOverview(const AuthManager& authManager,
                                                       const ComplaintManager& complaintManager,
                                                       const RoomManager& roomManager,
                                                       const MessManager& messManager,
                                                       const LeaveManager& leaveManager,
                                                       std::time_t now) const {
    HostelOverview ov;
    ov.generatedAt = now;

    if (authManager.isInitialized()) {
        ov.totalApprovedActiveStudents = static_cast<int>(authManager.countApprovedActiveStudents());
        ov.pendingStudentRegistrations = static_cast<int>(authManager.getPendingStudentProfiles().size());
    }

    RoomAnalytics rStats = computeRoomAnalytics(roomManager, now);
    ov.totalActiveBedCapacity = rStats.totalActiveCapacity;
    ov.occupiedBeds = rStats.occupiedBeds;
    ov.availableBeds = rStats.availableBeds;
    ov.hasOccupancyRate = rStats.hasOccupancyRate;
    ov.occupancyRatePercent = rStats.occupancyRatePercent;

    ComplaintAnalytics cStats = computeComplaintAnalytics(complaintManager, now);
    ov.totalComplaints = cStats.totalComplaints;
    ov.pendingComplaints = cStats.pendingComplaints;
    ov.escalatedComplaints = cStats.escalatedOverdueComplaints;
    for (const Complaint& c : complaintManager.getAllComplaints()) {
        if (c.getStatus() != "Resolved" && c.getPriority() == "P1") {
            ++ov.criticalActiveComplaints;
        }
    }

    if (messManager.isInitialized()) {
        const std::string localToday = CsvUtils::formatLocalDate(now, messManager.getTzOffsetMinutes() * 60);
        ov.messSummaryDate = localToday;
        MessAnalytics mStats = computeMessAnalytics(messManager, roomManager, leaveManager,
                                                    localToday, localToday, now);
        int enabledMeals = 0;
        int sumEligible = 0;
        int sumExpected = 0;
        for (const MealAnalyticsRow& row : mStats.mealRows) {
            if (row.enabled) {
                ++enabledMeals;
                ov.messEligibleResidents = std::max(ov.messEligibleResidents, row.eligibleResidents);
                sumEligible += row.eligibleResidents;
                sumExpected += row.expectedAttending;
            }
        }
        ov.messEstimatedMealsTotal = sumExpected;
        if (enabledMeals > 0 && sumEligible > 0) {
            ov.hasMessParticipationRate = true;
            ov.messParticipationRatePercent =
                (static_cast<double>(sumExpected) * 100.0) / static_cast<double>(sumEligible);
        }
    }

    LeaveAnalytics lStats = computeLeaveAnalytics(leaveManager, now);
    ov.pendingLeaveRequests = lStats.pendingRequests;
    ov.studentsCurrentlyOnLeave = lStats.currentlyOnApprovedLeave;

    return ov;
}

std::string AnalyticsManager::exportHostelOverviewCsv(const HostelOverview& ov) const {
    std::string out = CsvUtils::serializeExportRow({"metric", "value", "notes"});
    out += CsvUtils::serializeExportRow({"generatedAtUtc", CsvUtils::formatIsoUtc(ov.generatedAt), "Snapshot timestamp"});
    out += CsvUtils::serializeExportRow({"approvedActiveStudents", std::to_string(ov.totalApprovedActiveStudents), "Registered active students"});
    out += CsvUtils::serializeExportRow({"pendingStudentRegistrations", std::to_string(ov.pendingStudentRegistrations), "Awaiting warden approval"});
    out += CsvUtils::serializeExportRow({"totalActiveBedCapacity", std::to_string(ov.totalActiveBedCapacity), "Active rooms in active blocks"});
    out += CsvUtils::serializeExportRow({"occupiedBeds", std::to_string(ov.occupiedBeds), "Current active allocations"});
    out += CsvUtils::serializeExportRow({"availableBeds", std::to_string(ov.availableBeds), "Capacity minus occupied beds"});
    out += CsvUtils::serializeExportRow({"occupancyRatePercent", formatPercentOrNa(ov.hasOccupancyRate, ov.occupancyRatePercent), "%"});
    out += CsvUtils::serializeExportRow({"totalComplaints", std::to_string(ov.totalComplaints), "All recorded complaints"});
    out += CsvUtils::serializeExportRow({"pendingComplaints", std::to_string(ov.pendingComplaints), "Pending status"});
    out += CsvUtils::serializeExportRow({"criticalActiveComplaints", std::to_string(ov.criticalActiveComplaints), "P1 Pending or In Progress"});
    out += CsvUtils::serializeExportRow({"escalatedComplaints", std::to_string(ov.escalatedComplaints), "Overdue unresolved complaints"});
    out += CsvUtils::serializeExportRow({"messSummaryDate", ov.messSummaryDate, "Asia/Kolkata local date"});
    out += CsvUtils::serializeExportRow({"messPlannedMealsTotal", std::to_string(ov.messEstimatedMealsTotal), "Planned demand only (not actual consumption)"});
    out += CsvUtils::serializeExportRow({"messParticipationRatePercent", formatPercentOrNa(ov.hasMessParticipationRate, ov.messParticipationRatePercent), "%"});
    out += CsvUtils::serializeExportRow({"pendingLeaveRequests", std::to_string(ov.pendingLeaveRequests), "FIFO awaiting review"});
    out += CsvUtils::serializeExportRow({"studentsOnApprovedLeave", std::to_string(ov.studentsCurrentlyOnLeave), "Scheduled active leave window"});
    return out;
}

std::string AnalyticsManager::exportComplaintAnalyticsCsv(const ComplaintAnalytics& stats) const {
    std::string out = CsvUtils::serializeExportRow({"metric", "value"});
    out += CsvUtils::serializeExportRow({"totalComplaints", std::to_string(stats.totalComplaints)});
    out += CsvUtils::serializeExportRow({"pendingComplaints", std::to_string(stats.pendingComplaints)});
    out += CsvUtils::serializeExportRow({"inProgressComplaints", std::to_string(stats.inProgressComplaints)});
    out += CsvUtils::serializeExportRow({"resolvedComplaints", std::to_string(stats.resolvedComplaints)});
    out += CsvUtils::serializeExportRow({"escalatedOverdueComplaints", std::to_string(stats.escalatedOverdueComplaints)});
    out += CsvUtils::serializeExportRow({"p1Count", std::to_string(stats.p1Count)});
    out += CsvUtils::serializeExportRow({"p2Count", std::to_string(stats.p2Count)});
    out += CsvUtils::serializeExportRow({"p3Count", std::to_string(stats.p3Count)});
    out += CsvUtils::serializeExportRow({"p4Count", std::to_string(stats.p4Count)});
    out += CsvUtils::serializeExportRow({"resolutionRatePercent", formatPercentOrNa(stats.hasResolutionRate, stats.resolutionRatePercent)});
    out += CsvUtils::serializeExportRow({"meanResolutionMinutes", formatPercentOrNa(stats.hasMeanResolutionMinutes, stats.meanResolutionMinutes)});
    out += CsvUtils::serializeExportRow({"onTimeResolutionRatePercent", formatPercentOrNa(stats.hasOnTimeResolutionRate, stats.onTimeResolutionRatePercent)});
    for (const auto& cat : stats.categoryBreakdown) {
        out += CsvUtils::serializeExportRow({"category:" + cat.category, std::to_string(cat.count)});
    }
    return out;
}

std::string AnalyticsManager::exportRoomAnalyticsCsv(const RoomAnalytics& stats) const {
    std::string out = CsvUtils::serializeExportRow({"metric", "value"});
    out += CsvUtils::serializeExportRow({"totalBlocks", std::to_string(stats.totalBlocks)});
    out += CsvUtils::serializeExportRow({"activeBlocks", std::to_string(stats.activeBlocks)});
    out += CsvUtils::serializeExportRow({"totalRooms", std::to_string(stats.totalRooms)});
    out += CsvUtils::serializeExportRow({"activeRooms", std::to_string(stats.activeRooms)});
    out += CsvUtils::serializeExportRow({"inactiveRooms", std::to_string(stats.inactiveRooms)});
    out += CsvUtils::serializeExportRow({"totalActiveCapacity", std::to_string(stats.totalActiveCapacity)});
    out += CsvUtils::serializeExportRow({"occupiedBeds", std::to_string(stats.occupiedBeds)});
    out += CsvUtils::serializeExportRow({"availableBeds", std::to_string(stats.availableBeds)});
    out += CsvUtils::serializeExportRow({"fullyOccupiedRooms", std::to_string(stats.fullyOccupiedRooms)});
    out += CsvUtils::serializeExportRow({"partiallyOccupiedRooms", std::to_string(stats.partiallyOccupiedRooms)});
    out += CsvUtils::serializeExportRow({"vacantRooms", std::to_string(stats.vacantRooms)});
    out += CsvUtils::serializeExportRow({"occupancyRatePercent", formatPercentOrNa(stats.hasOccupancyRate, stats.occupancyRatePercent)});
    return out;
}

std::string AnalyticsManager::exportMessAnalyticsCsv(const MessAnalytics& stats) const {
    std::string out = CsvUtils::serializeExportRow({
        "mealDate", "meal", "enabled", "demandBasis", "eligibleResidents",
        "expectedPlannedMeals", "manualOptOuts", "leaveExclusions", "bothExcluded",
        "totalExcluded", "participationRatePercent"
    });
    for (const MealAnalyticsRow& r : stats.mealRows) {
        out += CsvUtils::serializeExportRow({
            r.mealDate,
            r.meal,
            r.enabled ? "1" : "0",
            r.demandBasis,
            std::to_string(r.eligibleResidents),
            std::to_string(r.expectedAttending),
            std::to_string(r.manualOptOuts),
            std::to_string(r.leaveExclusions),
            std::to_string(r.bothExcluded),
            std::to_string(r.totalExcluded),
            formatPercentOrNa(r.hasParticipationRate, r.participationRatePercent)
        });
    }
    return out;
}

std::string AnalyticsManager::exportLeaveAnalyticsCsv(const LeaveAnalytics& stats) const {
    std::string out = CsvUtils::serializeExportRow({"metric", "value"});
    out += CsvUtils::serializeExportRow({"totalRequests", std::to_string(stats.totalRequests)});
    out += CsvUtils::serializeExportRow({"pendingRequests", std::to_string(stats.pendingRequests)});
    out += CsvUtils::serializeExportRow({"approvedRequests", std::to_string(stats.approvedRequests)});
    out += CsvUtils::serializeExportRow({"rejectedRequests", std::to_string(stats.rejectedRequests)});
    out += CsvUtils::serializeExportRow({"cancelledRequests", std::to_string(stats.cancelledRequests)});
    out += CsvUtils::serializeExportRow({"currentlyOnApprovedLeave", std::to_string(stats.currentlyOnApprovedLeave)});
    out += CsvUtils::serializeExportRow({"upcomingApprovedLeaves", std::to_string(stats.upcomingApprovedLeaves)});
    return out;
}
