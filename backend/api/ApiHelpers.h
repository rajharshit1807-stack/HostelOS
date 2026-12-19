#ifndef API_HELPERS_H
#define API_HELPERS_H

#include <cstddef>
#include <ctime>
#include <string>
#include "crow_all.h"

#include "Complaint.h"
#include "dsa/CampusGraph.h"
#include "managers/HostelBackend.h"
#include "managers/MessManager.h"
#include "models/AnalyticsModels.h"
#include "models/CampusEdge.h"
#include "models/CampusNode.h"
#include "models/ComplaintEvent.h"
#include "models/HostelBlock.h"
#include "models/LeaveRequest.h"
#include "models/MealCountRecord.h"
#include "models/MealDeadline.h"
#include "models/MealPreference.h"
#include "models/MessMenuEntry.h"
#include "models/Room.h"
#include "models/RoomAllocation.h"
#include "models/RoomTransferRequest.h"
#include "models/StudentProfile.h"
#include "models/UserAccount.h"

namespace api {

constexpr std::size_t MAX_JSON_BODY_BYTES = 64 * 1024; // 64 KiB cap
constexpr std::size_t MAX_SHORT_TEXT_LEN = 200;
constexpr std::size_t MAX_LONG_TEXT_LEN = 2000;

std::string httpStatusToCode(int statusCode);
std::string trimCopy(const std::string& text);

crow::response makeJsonResponse(int statusCode, const crow::json::wvalue& body);
crow::response makeErrorResponse(int statusCode, const std::string& code, const std::string& message);
crow::response makeBackendErrorResponse(const BackendStatus& status);
crow::response makeCsvDownloadResponse(const std::string& filename, const std::string& csvContent);

// Request parsing & strict field validation helpers
bool parseJsonBody(const crow::request& req,
                   crow::json::rvalue& outJson,
                   int& outStatusCode,
                   std::string& outError);

bool getRequiredString(const crow::json::rvalue& obj,
                       const std::string& key,
                       std::size_t maxLen,
                       std::string& outValue,
                       std::string& outError);

bool getRequiredPassword(const crow::json::rvalue& obj,
                         const std::string& key,
                         std::size_t maxLen,
                         std::string& outValue,
                         std::string& outError);

bool getOptionalString(const crow::json::rvalue& obj,
                       const std::string& key,
                       std::size_t maxLen,
                       std::string& outValue,
                       std::string& outError);

bool getRequiredBool(const crow::json::rvalue& obj,
                     const std::string& key,
                     bool& outValue,
                     std::string& outError);

bool getOptionalBool(const crow::json::rvalue& obj,
                     const std::string& key,
                     bool defaultValue,
                     bool& outValue,
                     std::string& outError);

bool getRequiredInt(const crow::json::rvalue& obj,
                    const std::string& key,
                    int& outValue,
                    std::string& outError);

bool getOptionalInt(const crow::json::rvalue& obj,
                    const std::string& key,
                    int defaultValue,
                    int& outValue,
                    std::string& outError);

bool getRequiredInt64(const crow::json::rvalue& obj,
                      const std::string& key,
                      long long& outValue,
                      std::string& outError);

bool parseTimestampField(const crow::json::rvalue& obj,
                         const std::string& key,
                         bool required,
                         std::time_t defaultValue,
                         std::time_t& outTs,
                         std::string& outError);

bool parseQueryInt(const crow::query_string& params,
                   const std::string& key,
                   int defaultValue,
                   int& outValue,
                   std::string& outError);

bool parseQueryBool(const crow::query_string& params,
                    const std::string& key,
                    bool defaultValue,
                    bool& outValue,
                    std::string& outError);

bool parseQueryTimestamp(const crow::query_string& params,
                         const std::string& key,
                         std::time_t defaultValue,
                         std::time_t& outTs,
                         std::string& outError);

// Structured DTO -> Crow JSON serializers (strictly excluding secrets/password hashes)
crow::json::wvalue userToJson(const PublicUserView& user);
crow::json::wvalue studentToJson(const StudentProfile& profile);
crow::json::wvalue complaintToJson(const Complaint& c,
                                   std::time_t now,
                                   const std::string& viewerRole = "Student");
crow::json::wvalue complaintEventToJson(const ComplaintEvent& ev);
crow::json::wvalue blockToJson(const HostelBlock& b);
crow::json::wvalue roomAvailabilityToJson(const RoomAvailabilityView& r);
crow::json::wvalue roomWardenToJson(const Room& r);
crow::json::wvalue allocationToJson(const RoomAllocation& a);
crow::json::wvalue transferToJson(const RoomTransferRequest& t);
crow::json::wvalue menuEntryToJson(const MessMenuEntry& e);
crow::json::wvalue deadlineToJson(const MealDeadline& d);
crow::json::wvalue mealPrefToJson(const MealPreference& p);
crow::json::wvalue mealDemandToJson(const MealDemandSummary& d);
crow::json::wvalue mealCountToJson(const MealCountRecord& r);
crow::json::wvalue leaveToJson(const LeaveRequest& l);
crow::json::wvalue campusNodeToJson(const CampusNode& n);
crow::json::wvalue campusEdgeToJson(const CampusEdge& e);
crow::json::wvalue shortestPathToJson(const ShortestPathResult& r);
crow::json::wvalue complaintAnalyticsToJson(const ComplaintAnalytics& s);
crow::json::wvalue roomAnalyticsToJson(const RoomAnalytics& s);
crow::json::wvalue messAnalyticsToJson(const MessAnalytics& s);
crow::json::wvalue leaveAnalyticsToJson(const LeaveAnalytics& s);
crow::json::wvalue hostelOverviewToJson(const HostelOverview& o);

} // namespace api

#endif
