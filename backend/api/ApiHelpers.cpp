#include "api/ApiHelpers.h"

#include <cctype>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <vector>
#include "storage/CsvUtils.h"

namespace api {

namespace {

bool parseStrictLongLong(const std::string& raw, long long& outValue) {
    std::string s = trimCopy(raw);
    if (s.empty()) {
        return false;
    }
    try {
        std::size_t idx = 0;
        long long val = std::stoll(s, &idx, 10);
        if (idx != s.size()) {
            return false;
        }
        outValue = val;
        return true;
    } catch (...) {
        return false;
    }
}

std::string formatTwoDecimals(double val) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << val;
    return oss.str();
}

} // namespace

std::string httpStatusToCode(int statusCode) {
    switch (statusCode) {
        case 400: return "BAD_REQUEST";
        case 401: return "UNAUTHORIZED";
        case 403: return "FORBIDDEN";
        case 404: return "NOT_FOUND";
        case 405: return "METHOD_NOT_ALLOWED";
        case 409: return "CONFLICT";
        case 413: return "PAYLOAD_TOO_LARGE";
        case 429: return "TOO_MANY_REQUESTS";
        case 500: return "INTERNAL_ERROR";
        default: return statusCode >= 400 ? "REQUEST_FAILED" : "OK";
    }
}

std::string trimCopy(const std::string& text) {
    std::size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(start, end - start);
}

crow::response makeJsonResponse(int statusCode, const crow::json::wvalue& body) {
    crow::response res(statusCode, body.dump());
    res.set_header("Content-Type", "application/json; charset=utf-8");
    res.set_header("Cache-Control", "no-store");
    return res;
}

crow::response makeErrorResponse(int statusCode, const std::string& code, const std::string& message) {
    crow::json::wvalue body;
    body["ok"] = false;
    body["code"] = code.empty() ? httpStatusToCode(statusCode) : code;
    body["error"] = message;
    return makeJsonResponse(statusCode, body);
}

crow::response makeBackendErrorResponse(const BackendStatus& status) {
    std::string code = httpStatusToCode(status.httpStatus);
    if (status.message.find("Too many failed login") != std::string::npos) {
        return makeErrorResponse(429, "TOO_MANY_REQUESTS", status.message);
    }
    return makeErrorResponse(status.httpStatus, code, status.message);
}

crow::response makeCsvDownloadResponse(const std::string& filename, const std::string& csvContent) {
    crow::response res(200, csvContent);
    res.set_header("Content-Type", "text/csv; charset=utf-8");
    res.set_header("Content-Disposition", "attachment; filename=\"" + filename + "\"");
    res.set_header("Cache-Control", "no-store");
    return res;
}

bool parseJsonBody(const crow::request& req,
                   crow::json::rvalue& outJson,
                   int& outStatusCode,
                   std::string& outError) {
    if (req.body.size() > MAX_JSON_BODY_BYTES) {
        outStatusCode = 413;
        outError = "Request body exceeds maximum allowed size of 64 KiB.";
        return false;
    }
    if (trimCopy(req.body).empty()) {
        outStatusCode = 400;
        outError = "JSON request body is required.";
        return false;
    }
    crow::json::rvalue parsed = crow::json::load(req.body);
    if (!parsed || parsed.t() != crow::json::type::Object) {
        outStatusCode = 400;
        outError = "Malformed JSON or non-object JSON payload.";
        return false;
    }
    outJson = std::move(parsed);
    return true;
}

bool getRequiredString(const crow::json::rvalue& obj,
                       const std::string& key,
                       std::size_t maxLen,
                       std::string& outValue,
                       std::string& outError) {
    if (!obj.has(key) || obj[key].t() != crow::json::type::String) {
        outError = "Missing or non-string field '" + key + "'.";
        return false;
    }
    std::string raw(obj[key].s());
    if (raw.size() > maxLen) {
        outError = "Field '" + key + "' exceeds maximum length of " + std::to_string(maxLen) + " characters.";
        return false;
    }
    std::string trimmed = trimCopy(raw);
    if (trimmed.empty()) {
        outError = "Field '" + key + "' cannot be blank.";
        return false;
    }
    outValue = trimmed;
    return true;
}

bool getRequiredPassword(const crow::json::rvalue& obj,
                         const std::string& key,
                         std::size_t maxLen,
                         std::string& outValue,
                         std::string& outError) {
    if (!obj.has(key) || obj[key].t() != crow::json::type::String) {
        outError = "Missing or non-string field '" + key + "'.";
        return false;
    }
    std::string raw(obj[key].s());
    if (raw.empty()) {
        outError = "Field '" + key + "' cannot be empty.";
        return false;
    }
    if (raw.size() > maxLen) {
        outError = "Field '" + key + "' exceeds maximum length of " + std::to_string(maxLen) + " characters.";
        return false;
    }
    outValue = raw; // Preserves exact entered password including leading/trailing whitespace
    return true;
}

bool getOptionalString(const crow::json::rvalue& obj,
                       const std::string& key,
                       std::size_t maxLen,
                       std::string& outValue,
                       std::string& outError) {
    if (!obj.has(key) || obj[key].t() == crow::json::type::Null) {
        outValue.clear();
        return true;
    }
    if (obj[key].t() != crow::json::type::String) {
        outError = "Field '" + key + "' must be a string.";
        return false;
    }
    std::string raw(obj[key].s());
    if (raw.size() > maxLen) {
        outError = "Field '" + key + "' exceeds maximum length of " + std::to_string(maxLen) + " characters.";
        return false;
    }
    outValue = trimCopy(raw);
    return true;
}

bool getRequiredBool(const crow::json::rvalue& obj,
                     const std::string& key,
                     bool& outValue,
                     std::string& outError) {
    if (!obj.has(key) ||
        (obj[key].t() != crow::json::type::True && obj[key].t() != crow::json::type::False)) {
        outError = "Missing or non-boolean field '" + key + "'.";
        return false;
    }
    outValue = obj[key].b();
    return true;
}

bool getOptionalBool(const crow::json::rvalue& obj,
                     const std::string& key,
                     bool defaultValue,
                     bool& outValue,
                     std::string& outError) {
    if (!obj.has(key) || obj[key].t() == crow::json::type::Null) {
        outValue = defaultValue;
        return true;
    }
    if (obj[key].t() != crow::json::type::True && obj[key].t() != crow::json::type::False) {
        outError = "Field '" + key + "' must be a boolean.";
        return false;
    }
    outValue = obj[key].b();
    return true;
}

bool getRequiredInt(const crow::json::rvalue& obj,
                    const std::string& key,
                    int& outValue,
                    std::string& outError) {
    long long v = 0;
    if (!getRequiredInt64(obj, key, v, outError)) {
        return false;
    }
    if (v < std::numeric_limits<int>::min() || v > std::numeric_limits<int>::max()) {
        outError = "Field '" + key + "' integer value is out of range.";
        return false;
    }
    outValue = static_cast<int>(v);
    return true;
}

bool getOptionalInt(const crow::json::rvalue& obj,
                    const std::string& key,
                    int defaultValue,
                    int& outValue,
                    std::string& outError) {
    if (!obj.has(key) || obj[key].t() == crow::json::type::Null) {
        outValue = defaultValue;
        return true;
    }
    return getRequiredInt(obj, key, outValue, outError);
}

bool getRequiredInt64(const crow::json::rvalue& obj,
                      const std::string& key,
                      long long& outValue,
                      std::string& outError) {
    if (!obj.has(key) || obj[key].t() != crow::json::type::Number) {
        outError = "Missing or non-numeric field '" + key + "'.";
        return false;
    }
    if (obj[key].nt() == crow::json::num_type::Floating_point) {
        outError = "Field '" + key + "' must be an integer.";
        return false;
    }
    outValue = obj[key].i();
    return true;
}

bool parseTimestampField(const crow::json::rvalue& obj,
                         const std::string& key,
                         bool required,
                         std::time_t defaultValue,
                         std::time_t& outTs,
                         std::string& outError) {
    if (!obj.has(key) || obj[key].t() == crow::json::type::Null) {
        if (required) {
            outError = "Missing required timestamp field '" + key + "'.";
            return false;
        }
        outTs = defaultValue;
        return true;
    }
    if (obj[key].t() == crow::json::type::Number) {
        if (obj[key].nt() == crow::json::num_type::Floating_point) {
            outError = "Timestamp field '" + key + "' must be an integer or ISO-8601 UTC string.";
            return false;
        }
        long long rawVal = obj[key].i();
        if (rawVal < 0) {
            outError = "Timestamp field '" + key + "' cannot be negative.";
            return false;
        }
        outTs = static_cast<std::time_t>(rawVal);
        return true;
    }
    if (obj[key].t() == crow::json::type::String) {
        std::string iso = trimCopy(std::string(obj[key].s()));
        if (iso.empty()) {
            if (required) {
                outError = "Timestamp field '" + key + "' cannot be empty.";
                return false;
            }
            outTs = defaultValue;
            return true;
        }
        std::time_t parsed = 0;
        if (!CsvUtils::parseIsoUtc(iso, parsed) || parsed <= 0) {
            outError = "Invalid ISO-8601 UTC timestamp for '" + key + "' (expected YYYY-MM-DDTHH:MM:SSZ or epoch seconds).";
            return false;
        }
        outTs = parsed;
        return true;
    }
    outError = "Timestamp field '" + key + "' must be epoch seconds or ISO-8601 UTC string.";
    return false;
}

bool parseQueryInt(const crow::query_string& params,
                   const std::string& key,
                   int defaultValue,
                   int& outValue,
                   std::string& outError) {
    const char* raw = params.get(key);
    if (raw == nullptr || std::string(raw).empty()) {
        outValue = defaultValue;
        return true;
    }
    long long parsed = 0;
    if (!parseStrictLongLong(raw, parsed) ||
        parsed < std::numeric_limits<int>::min() ||
        parsed > std::numeric_limits<int>::max()) {
        outError = "Query parameter '" + key + "' must be a valid integer.";
        return false;
    }
    outValue = static_cast<int>(parsed);
    return true;
}

bool parseQueryBool(const crow::query_string& params,
                    const std::string& key,
                    bool defaultValue,
                    bool& outValue,
                    std::string& outError) {
    const char* raw = params.get(key);
    if (raw == nullptr || std::string(raw).empty()) {
        outValue = defaultValue;
        return true;
    }
    std::string val = trimCopy(raw);
    for (char& ch : val) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    if (val == "true" || val == "1" || val == "yes") {
        outValue = true;
        return true;
    }
    if (val == "false" || val == "0" || val == "no") {
        outValue = false;
        return true;
    }
    outError = "Query parameter '" + key + "' must be a boolean (true/false/1/0).";
    return false;
}

bool parseQueryTimestamp(const crow::query_string& params,
                         const std::string& key,
                         std::time_t defaultValue,
                         std::time_t& outTs,
                         std::string& outError) {
    const char* raw = params.get(key);
    if (raw == nullptr || trimCopy(raw).empty()) {
        outTs = defaultValue;
        return true;
    }
    std::string s = trimCopy(raw);
    long long numericVal = 0;
    if (parseStrictLongLong(s, numericVal)) {
        if (numericVal < 0) {
            outError = "Query timestamp '" + key + "' cannot be negative.";
            return false;
        }
        outTs = static_cast<std::time_t>(numericVal);
        return true;
    }
    std::time_t parsedIso = 0;
    if (!CsvUtils::parseIsoUtc(s, parsedIso) || parsedIso <= 0) {
        outError = "Query timestamp '" + key + "' must be epoch seconds or YYYY-MM-DDTHH:MM:SSZ.";
        return false;
    }
    outTs = parsedIso;
    return true;
}

crow::json::wvalue userToJson(const PublicUserView& user) {
    crow::json::wvalue j;
    j["userId"] = user.userId;
    j["name"] = user.name;
    j["role"] = user.role;
    j["approvalStatus"] = user.approvalStatus;
    j["active"] = user.active;
    j["createdAt"] = static_cast<long long>(user.createdAt);
    j["createdAtUtc"] = CsvUtils::formatIsoUtc(user.createdAt);
    return j;
}

crow::json::wvalue studentToJson(const StudentProfile& profile) {
    crow::json::wvalue j;
    j["studentId"] = profile.getStudentId();
    j["userId"] = profile.getUserId();
    j["rollNumber"] = profile.getRollNumber();
    j["preferredRoomId"] = profile.getPreferredRoomId();
    return j;
}

crow::json::wvalue complaintToJson(const Complaint& c,
                                   std::time_t now,
                                   const std::string& viewerRole) {
    crow::json::wvalue j;
    j["complaintId"] = c.getComplaintId();
    j["studentId"] = c.getStudentId();
    j["roomNumber"] = c.getRoomNumber();
    j["category"] = c.getCategory();
    j["issue"] = c.getIssue();
    j["description"] = c.getDescription();
    j["priority"] = c.getPriority();
    j["status"] = c.getStatus();
    j["safetyHazard"] = c.isSafetyHazard();
    j["needsWardenReview"] = c.getNeedsWardenReview();
    j["resolutionNotes"] = c.getResolutionNotes();
    j["priorityChangeReason"] = c.getPriorityChangeReason();
    j["createdAt"] = static_cast<long long>(c.getCreatedAt());
    j["createdAtUtc"] = CsvUtils::formatIsoUtc(c.getCreatedAt());
    j["warningAt"] = static_cast<long long>(c.getWarningAt());
    j["warningAtUtc"] = CsvUtils::formatIsoUtc(c.getWarningAt());
    j["deadlineAt"] = static_cast<long long>(c.getDeadlineAt());
    j["deadlineAtUtc"] = CsvUtils::formatIsoUtc(c.getDeadlineAt());
    j["startedAt"] = static_cast<long long>(c.getStartedAt());
    j["startedAtUtc"] = c.getStartedAt() > 0 ? CsvUtils::formatIsoUtc(c.getStartedAt()) : "";
    j["resolvedAt"] = static_cast<long long>(c.getResolvedAt());
    j["resolvedAtUtc"] = c.getResolvedAt() > 0 ? CsvUtils::formatIsoUtc(c.getResolvedAt()) : "";
    j["updatedAt"] = static_cast<long long>(c.getUpdatedAt());
    j["updatedAtUtc"] = CsvUtils::formatIsoUtc(c.getUpdatedAt());
    j["approachingDeadline"] = c.isApproachingDeadline(now);
    j["escalated"] = c.isEscalated(now);
    j["missedDeadline"] = c.wasDeadlineMissed();
    j["overdueSeconds"] = c.getOverdueSeconds(now);
    j["resolutionDurationSeconds"] = c.getResolutionDurationSeconds();
    j["deadlineState"] = c.getDeadlineState(now);
    if (c.isSafetyHazard() || c.getPriority() == "P1") {
        if (viewerRole == "Warden") {
            j["safetyInstructions"] =
                "Immediate safety risk reported. Arrange urgent assistance from the appropriate maintenance or campus emergency team and ensure the affected area is safe.";
        } else {
            j["safetyInstructions"] =
                "Immediate safety risk detected. Stay away from the affected area and contact your hostel warden or campus emergency services immediately.";
        }
    }
    return j;
}

crow::json::wvalue complaintEventToJson(const ComplaintEvent& ev) {
    crow::json::wvalue j;
    j["eventId"] = ev.eventId;
    j["complaintId"] = ev.complaintId;
    j["actorId"] = ev.actorId;
    j["eventType"] = ev.eventType;
    j["oldValue"] = ev.oldValue;
    j["newValue"] = ev.newValue;
    j["reason"] = ev.reason;
    j["createdAt"] = static_cast<long long>(ev.createdAt);
    j["createdAtUtc"] = CsvUtils::formatIsoUtc(ev.createdAt);
    return j;
}

crow::json::wvalue blockToJson(const HostelBlock& b) {
    crow::json::wvalue j;
    j["blockId"] = b.getBlockId();
    j["name"] = b.getName();
    j["nodeId"] = b.getNodeId();
    j["active"] = b.isActive();
    return j;
}

crow::json::wvalue roomAvailabilityToJson(const RoomAvailabilityView& r) {
    crow::json::wvalue j;
    j["roomId"] = r.roomId;
    j["blockId"] = r.blockId;
    j["blockName"] = r.blockName;
    j["roomNumber"] = r.roomNumber;
    j["capacity"] = r.capacity;
    j["occupiedCount"] = r.occupiedCount;
    j["availableBeds"] = r.availableBeds;
    j["active"] = r.active;
    return j;
}

crow::json::wvalue roomWardenToJson(const Room& r) {
    crow::json::wvalue j;
    j["roomId"] = r.getRoomId();
    j["blockId"] = r.getBlockId();
    j["roomNumber"] = r.getRoomNumber();
    j["capacity"] = r.getCapacity();
    j["occupiedCount"] = r.getOccupiedCount();
    j["availableBeds"] = r.getAvailableBeds();
    j["active"] = r.isActive();
    crow::json::wvalue::list occ;
    for (const std::string& id : r.getOccupantIds()) {
        occ.push_back(id);
    }
    j["occupantIds"] = std::move(occ);
    return j;
}

crow::json::wvalue allocationToJson(const RoomAllocation& a) {
    crow::json::wvalue j;
    j["allocationId"] = a.getAllocationId();
    j["studentId"] = a.getStudentId();
    j["roomId"] = a.getRoomId();
    j["startAt"] = static_cast<long long>(a.getStartAt());
    j["startAtUtc"] = CsvUtils::formatIsoUtc(a.getStartAt());
    j["endAt"] = static_cast<long long>(a.getEndAt());
    j["endAtUtc"] = a.getEndAt() > 0 ? CsvUtils::formatIsoUtc(a.getEndAt()) : "";
    j["active"] = a.isActive();
    return j;
}

crow::json::wvalue transferToJson(const RoomTransferRequest& t) {
    crow::json::wvalue j;
    j["transferId"] = t.getTransferId();
    j["studentId"] = t.getStudentId();
    j["fromRoomId"] = t.getFromRoomId();
    j["toRoomId"] = t.getToRoomId();
    j["reason"] = t.getReason();
    j["status"] = t.getStatus();
    j["createdAt"] = static_cast<long long>(t.getCreatedAt());
    j["createdAtUtc"] = CsvUtils::formatIsoUtc(t.getCreatedAt());
    j["decidedAt"] = static_cast<long long>(t.getDecidedAt());
    j["decidedAtUtc"] = t.getDecidedAt() > 0 ? CsvUtils::formatIsoUtc(t.getDecidedAt()) : "";
    j["decidedBy"] = t.getDecidedBy();
    j["decisionNote"] = t.getDecisionNote();
    return j;
}

crow::json::wvalue menuEntryToJson(const MessMenuEntry& e) {
    crow::json::wvalue j;
    j["weekday"] = e.getWeekday();
    j["meal"] = e.getMeal();
    j["menuText"] = e.getMenuText();
    j["enabled"] = e.isEnabled();
    return j;
}

crow::json::wvalue deadlineToJson(const MealDeadline& d) {
    crow::json::wvalue j;
    j["meal"] = d.getMeal();
    j["cutoffTime"] = d.getCutoffTime();
    j["dayOffset"] = d.getDayOffset();
    j["serviceTime"] = d.getServiceTime();
    return j;
}

crow::json::wvalue mealPrefToJson(const MealPreference& p) {
    crow::json::wvalue j;
    j["studentId"] = p.getStudentId();
    j["mealDate"] = p.getMealDate();
    j["meal"] = p.getMeal();
    j["attending"] = p.isAttending();
    j["updatedAt"] = static_cast<long long>(p.getUpdatedAt());
    j["updatedAtUtc"] = CsvUtils::formatIsoUtc(p.getUpdatedAt());
    return j;
}

crow::json::wvalue mealDemandToJson(const MealDemandSummary& d) {
    crow::json::wvalue j;
    j["mealDate"] = d.mealDate;
    j["meal"] = d.meal;
    j["enabled"] = d.enabled;
    j["finalized"] = d.finalized;
    j["demandBasis"] = d.finalized
        ? "Finalized Planned Demand (not actual consumption)"
        : "Live Estimated Planned Demand (not actual consumption)";
    j["eligibleResidents"] = d.eligibleResidents;
    j["manualOptOuts"] = d.manualOptOuts;
    j["leaveExclusions"] = d.leaveExclusions;
    j["bothExcluded"] = d.bothExcluded;
    j["totalExcluded"] = d.totalExcluded;
    j["expectedCount"] = d.expectedCount;
    j["cutoffAt"] = static_cast<long long>(d.cutoffAt);
    j["cutoffAtUtc"] = CsvUtils::formatIsoUtc(d.cutoffAt);
    j["serviceAt"] = static_cast<long long>(d.serviceAt);
    j["serviceAtUtc"] = CsvUtils::formatIsoUtc(d.serviceAt);
    j["finalisedAt"] = static_cast<long long>(d.finalisedAt);
    j["finalisedAtUtc"] = d.finalisedAt > 0 ? CsvUtils::formatIsoUtc(d.finalisedAt) : "";
    return j;
}

crow::json::wvalue mealCountToJson(const MealCountRecord& r) {
    crow::json::wvalue j;
    j["mealDate"] = r.getMealDate();
    j["meal"] = r.getMeal();
    j["finalCount"] = r.getFinalCount();
    j["demandBasis"] = "Finalized Planned Demand (not actual consumption)";
    j["cutoffAt"] = static_cast<long long>(r.getCutoffAt());
    j["cutoffAtUtc"] = CsvUtils::formatIsoUtc(r.getCutoffAt());
    j["finalisedAt"] = static_cast<long long>(r.getFinalisedAt());
    j["finalisedAtUtc"] = CsvUtils::formatIsoUtc(r.getFinalisedAt());
    return j;
}

crow::json::wvalue leaveToJson(const LeaveRequest& l) {
    crow::json::wvalue j;
    j["leaveId"] = l.getLeaveId();
    j["studentId"] = l.getStudentId();
    j["departureAt"] = static_cast<long long>(l.getDepartureAt());
    j["departureAtUtc"] = CsvUtils::formatIsoUtc(l.getDepartureAt());
    j["returnAt"] = static_cast<long long>(l.getReturnAt());
    j["returnAtUtc"] = CsvUtils::formatIsoUtc(l.getReturnAt());
    j["reason"] = l.getReason();
    j["status"] = l.getStatus();
    j["createdAt"] = static_cast<long long>(l.getCreatedAt());
    j["createdAtUtc"] = CsvUtils::formatIsoUtc(l.getCreatedAt());
    j["updatedAt"] = static_cast<long long>(l.getUpdatedAt());
    j["updatedAtUtc"] = CsvUtils::formatIsoUtc(l.getUpdatedAt());
    j["decidedAt"] = static_cast<long long>(l.getDecidedAt());
    j["decidedAtUtc"] = l.getDecidedAt() > 0 ? CsvUtils::formatIsoUtc(l.getDecidedAt()) : "";
    j["decidedBy"] = l.getDecidedBy();
    j["decisionNote"] = l.getDecisionNote();
    return j;
}

crow::json::wvalue campusNodeToJson(const CampusNode& n) {
    crow::json::wvalue j;
    j["nodeId"] = n.getNodeId();
    j["name"] = n.getName();
    j["type"] = n.getType();
    return j;
}

crow::json::wvalue campusEdgeToJson(const CampusEdge& e) {
    crow::json::wvalue j;
    j["fromNodeId"] = e.getFromNodeId();
    j["toNodeId"] = e.getToNodeId();
    j["distanceMetres"] = e.getDistanceMetres();
    return j;
}

crow::json::wvalue shortestPathToJson(const ShortestPathResult& r) {
    crow::json::wvalue j;
    j["success"] = r.success;
    j["reachable"] = r.reachable;
    j["sourceNodeId"] = r.sourceNodeId;
    j["destinationNodeId"] = r.destinationNodeId;
    j["totalDistanceMetres"] = r.totalDistanceMetres;
    j["distanceUnit"] = "metres";
    j["errorMessage"] = r.errorMessage;
    crow::json::wvalue::list steps;
    for (const RouteStep& st : r.path) {
        crow::json::wvalue step;
        step["nodeId"] = st.nodeId;
        step["name"] = st.name;
        step["type"] = st.type;
        step["cumulativeDistanceMetres"] = st.cumulativeDistanceMetres;
        steps.push_back(std::move(step));
    }
    j["path"] = std::move(steps);
    return j;
}

crow::json::wvalue complaintAnalyticsToJson(const ComplaintAnalytics& s) {
    crow::json::wvalue j;
    j["generatedAt"] = static_cast<long long>(s.generatedAt);
    j["generatedAtUtc"] = CsvUtils::formatIsoUtc(s.generatedAt);
    j["fromAt"] = static_cast<long long>(s.fromAt);
    j["toAt"] = static_cast<long long>(s.toAt);
    j["categoryFilter"] = s.categoryFilter;
    j["priorityFilter"] = s.priorityFilter;
    j["blockFilter"] = s.blockFilter;
    j["totalComplaints"] = s.totalComplaints;
    j["pendingComplaints"] = s.pendingComplaints;
    j["inProgressComplaints"] = s.inProgressComplaints;
    j["resolvedComplaints"] = s.resolvedComplaints;
    j["escalatedOverdueComplaints"] = s.escalatedOverdueComplaints;
    j["p1Count"] = s.p1Count;
    j["p2Count"] = s.p2Count;
    j["p3Count"] = s.p3Count;
    j["p4Count"] = s.p4Count;
    crow::json::wvalue::list cats;
    for (const CategoryCountMetric& cm : s.categoryBreakdown) {
        crow::json::wvalue item;
        item["category"] = cm.category;
        item["count"] = cm.count;
        cats.push_back(std::move(item));
    }
    j["categoryBreakdown"] = std::move(cats);
    j["hasResolutionRate"] = s.hasResolutionRate;
    if (s.hasResolutionRate) {
        j["resolutionRatePercent"] = s.resolutionRatePercent;
        j["resolutionRateDisplay"] = formatTwoDecimals(s.resolutionRatePercent) + "%";
    } else {
        j["resolutionRatePercent"] = nullptr;
        j["resolutionRateDisplay"] = "N/A";
    }
    j["reliableResolvedCount"] = s.reliableResolvedCount;
    j["hasMeanResolutionMinutes"] = s.hasMeanResolutionMinutes;
    if (s.hasMeanResolutionMinutes) {
        j["meanResolutionMinutes"] = s.meanResolutionMinutes;
        j["meanResolutionDisplay"] = formatTwoDecimals(s.meanResolutionMinutes) + " min";
    } else {
        j["meanResolutionMinutes"] = nullptr;
        j["meanResolutionDisplay"] = "N/A";
    }
    j["hasOnTimeResolutionRate"] = s.hasOnTimeResolutionRate;
    if (s.hasOnTimeResolutionRate) {
        j["onTimeResolutionRatePercent"] = s.onTimeResolutionRatePercent;
        j["onTimeResolutionDisplay"] = formatTwoDecimals(s.onTimeResolutionRatePercent) + "%";
    } else {
        j["onTimeResolutionRatePercent"] = nullptr;
        j["onTimeResolutionDisplay"] = "N/A";
    }
    return j;
}

crow::json::wvalue roomAnalyticsToJson(const RoomAnalytics& s) {
    crow::json::wvalue j;
    j["generatedAt"] = static_cast<long long>(s.generatedAt);
    j["generatedAtUtc"] = CsvUtils::formatIsoUtc(s.generatedAt);
    j["totalBlocks"] = s.totalBlocks;
    j["activeBlocks"] = s.activeBlocks;
    j["totalRooms"] = s.totalRooms;
    j["activeRooms"] = s.activeRooms;
    j["inactiveRooms"] = s.inactiveRooms;
    j["totalActiveCapacity"] = s.totalActiveCapacity;
    j["occupiedBeds"] = s.occupiedBeds;
    j["availableBeds"] = s.availableBeds;
    j["fullyOccupiedRooms"] = s.fullyOccupiedRooms;
    j["partiallyOccupiedRooms"] = s.partiallyOccupiedRooms;
    j["vacantRooms"] = s.vacantRooms;
    j["hasOccupancyRate"] = s.hasOccupancyRate;
    if (s.hasOccupancyRate) {
        j["occupancyRatePercent"] = s.occupancyRatePercent;
        j["occupancyRateDisplay"] = formatTwoDecimals(s.occupancyRatePercent) + "%";
    } else {
        j["occupancyRatePercent"] = nullptr;
        j["occupancyRateDisplay"] = "N/A";
    }
    return j;
}

crow::json::wvalue messAnalyticsToJson(const MessAnalytics& s) {
    crow::json::wvalue j;
    j["generatedAt"] = static_cast<long long>(s.generatedAt);
    j["generatedAtUtc"] = CsvUtils::formatIsoUtc(s.generatedAt);
    j["fromDate"] = s.fromDate;
    j["toDate"] = s.toDate;
    j["note"] = "Planned meal demand computed from eligible residents, opt-outs, and approved leaves (not actual food consumption).";
    crow::json::wvalue::list rows;
    for (const MealAnalyticsRow& r : s.mealRows) {
        crow::json::wvalue row;
        row["mealDate"] = r.mealDate;
        row["meal"] = r.meal;
        row["enabled"] = r.enabled;
        row["finalized"] = r.finalized;
        row["demandBasis"] = r.demandBasis;
        row["eligibleResidents"] = r.eligibleResidents;
        row["expectedAttending"] = r.expectedAttending;
        row["manualOptOuts"] = r.manualOptOuts;
        row["leaveExclusions"] = r.leaveExclusions;
        row["bothExcluded"] = r.bothExcluded;
        row["totalExcluded"] = r.totalExcluded;
        row["hasParticipationRate"] = r.hasParticipationRate;
        if (r.hasParticipationRate) {
            row["participationRatePercent"] = r.participationRatePercent;
            row["participationRateDisplay"] = formatTwoDecimals(r.participationRatePercent) + "%";
        } else {
            row["participationRatePercent"] = nullptr;
            row["participationRateDisplay"] = "N/A";
        }
        rows.push_back(std::move(row));
    }
    j["mealRows"] = std::move(rows);
    return j;
}

crow::json::wvalue leaveAnalyticsToJson(const LeaveAnalytics& s) {
    crow::json::wvalue j;
    j["generatedAt"] = static_cast<long long>(s.generatedAt);
    j["generatedAtUtc"] = CsvUtils::formatIsoUtc(s.generatedAt);
    j["fromAt"] = static_cast<long long>(s.fromAt);
    j["toAt"] = static_cast<long long>(s.toAt);
    j["totalRequests"] = s.totalRequests;
    j["pendingRequests"] = s.pendingRequests;
    j["approvedRequests"] = s.approvedRequests;
    j["rejectedRequests"] = s.rejectedRequests;
    j["cancelledRequests"] = s.cancelledRequests;
    j["currentlyOnApprovedLeave"] = s.currentlyOnApprovedLeave;
    j["upcomingApprovedLeaves"] = s.upcomingApprovedLeaves;
    return j;
}

crow::json::wvalue hostelOverviewToJson(const HostelOverview& o) {
    crow::json::wvalue j;
    j["generatedAt"] = static_cast<long long>(o.generatedAt);
    j["generatedAtUtc"] = CsvUtils::formatIsoUtc(o.generatedAt);
    j["totalApprovedActiveStudents"] = o.totalApprovedActiveStudents;
    j["pendingStudentRegistrations"] = o.pendingStudentRegistrations;
    j["totalActiveBedCapacity"] = o.totalActiveBedCapacity;
    j["occupiedBeds"] = o.occupiedBeds;
    j["availableBeds"] = o.availableBeds;
    j["hasOccupancyRate"] = o.hasOccupancyRate;
    if (o.hasOccupancyRate) {
        j["occupancyRatePercent"] = o.occupancyRatePercent;
        j["occupancyRateDisplay"] = formatTwoDecimals(o.occupancyRatePercent) + "%";
    } else {
        j["occupancyRatePercent"] = nullptr;
        j["occupancyRateDisplay"] = "N/A";
    }
    j["totalComplaints"] = o.totalComplaints;
    j["pendingComplaints"] = o.pendingComplaints;
    j["criticalActiveComplaints"] = o.criticalActiveComplaints;
    j["escalatedComplaints"] = o.escalatedComplaints;
    j["messSummaryDate"] = o.messSummaryDate;
    j["messEligibleResidents"] = o.messEligibleResidents;
    j["messEstimatedMealsTotal"] = o.messEstimatedMealsTotal;
    j["messDemandNote"] = "Planned meal demand only (not actual consumption).";
    j["hasMessParticipationRate"] = o.hasMessParticipationRate;
    if (o.hasMessParticipationRate) {
        j["messParticipationRatePercent"] = o.messParticipationRatePercent;
        j["messParticipationRateDisplay"] = formatTwoDecimals(o.messParticipationRatePercent) + "%";
    } else {
        j["messParticipationRatePercent"] = nullptr;
        j["messParticipationRateDisplay"] = "N/A";
    }
    j["pendingLeaveRequests"] = o.pendingLeaveRequests;
    j["studentsCurrentlyOnLeave"] = o.studentsCurrentlyOnLeave;
    return j;
}

} // namespace api
