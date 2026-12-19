#include "api/ApiServer.h"

#include <chrono>
#include <vector>
#include "api/ApiHelpers.h"
#include "storage/CsvUtils.h"

namespace api {

namespace {

// Validates optional date filter range (empty bounds permitted)
bool isValidDateFilterRange(const std::string& fromDate,
                            const std::string& toDate,
                            std::string& outError) {
    if (!fromDate.empty() && !CsvUtils::isValidDateString(fromDate)) {
        outError = "Invalid 'fromDate' (expected YYYY-MM-DD).";
        return false;
    }
    if (!toDate.empty() && !CsvUtils::isValidDateString(toDate)) {
        outError = "Invalid 'toDate' (expected YYYY-MM-DD).";
        return false;
    }
    if (!fromDate.empty() && !toDate.empty() && fromDate > toDate) {
        outError = "'fromDate' cannot be later than 'toDate'.";
        return false;
    }
    return true;
}

// Validates required mess analytics date range (both bounds mandatory, max 366 inclusive days)
bool isValidRequiredMessAnalyticsRange(const std::string& fromDate,
                                       const std::string& toDate,
                                       std::string& outError) {
    if (fromDate.empty() || toDate.empty()) {
        outError = "Query parameters 'fromDate' and 'toDate' (YYYY-MM-DD) are required.";
        return false;
    }
    if (!isValidDateFilterRange(fromDate, toDate, outError)) {
        return false;
    }
    const std::string maxEndDate = CsvUtils::addDaysToDate(fromDate, 365); // 366 inclusive days max
    if (maxEndDate.empty() || toDate > maxEndDate) {
        outError = "Mess analytics date range exceeds the maximum supported limit of 366 days.";
        return false;
    }
    return true;
}

} // namespace

HostelApiServer::HostelApiServer(const ApiServerConfig& cfg,
                                 std::function<std::time_t()> customClock)
    : config(cfg),
      backend(cfg.dataDir),
      auth(backend, cfg),
      clockFn(std::move(customClock)),
      routesConfigured(false),
      running(false) {
    app.get_middleware<ApiSecurityMiddleware>().authMiddleware = &auth;
    app.loglevel(crow::LogLevel::Warning);
}

HostelApiServer::~HostelApiServer() {
    stop();
}

std::time_t HostelApiServer::currentTime() const {
    return clockFn ? clockFn() : std::time(nullptr);
}

bool HostelApiServer::initialize(std::string& errorMessage) {
    return backend.initialize(errorMessage, currentTime());
}

bool HostelApiServer::requiresCliSetup() const {
    return backend.canRegisterInitialWarden();
}

bool HostelApiServer::runCliInitialWardenSetup(const std::string& name,
                                               const std::string& password,
                                               std::string& outWardenId,
                                               std::string& errorMessage) {
    BackendStatus st = backend.registerInitialWarden(name, password, outWardenId, currentTime());
    if (!st.ok) {
        errorMessage = st.message;
        return false;
    }
    return true;
}

void HostelApiServer::configureRoutes() {
    if (routesConfigured.exchange(true)) {
        return;
    }
    registerHealthRoutes();
    registerAuthRoutes();
    registerComplaintRoutes();
    registerRoomRoutes();
    registerMessRoutes();
    registerLeaveRoutes();
    registerCampusRoutes();
    registerAnalyticsRoutes();
    registerCatchallRoute();
}

void HostelApiServer::runBlocking() {
    configureRoutes();
    running.store(true);
    app.bindaddr(config.bindAddress)
       .port(static_cast<std::uint16_t>(config.port))
       .multithreaded()
       .run();
    running.store(false);
}

bool HostelApiServer::startAsync(std::string& errorMessage) {
    configureRoutes();
    serverFuture = app.bindaddr(config.bindAddress)
                      .port(static_cast<std::uint16_t>(config.port))
                      .multithreaded()
                      .run_async();
    if (app.wait_for_server_start(std::chrono::milliseconds(5000)) == std::cv_status::timeout) {
        errorMessage = "Timed out waiting for Crow HTTP server startup.";
        return false;
    }
    running.store(true);
    return true;
}

void HostelApiServer::stop() {
    if (running.exchange(false)) {
        app.stop();
        if (serverFuture.valid()) {
            serverFuture.wait();
        }
    }
}

std::uint16_t HostelApiServer::boundPort() const {
    return const_cast<HostelCrowApp&>(app).port();
}

// =========================================================================
// HEALTH ROUTE
// =========================================================================

void HostelApiServer::registerHealthRoutes() {
    CROW_ROUTE(app, "/api/health").methods(crow::HTTPMethod::Get)([this]() {
        crow::json::wvalue body;
        body["ok"] = true;
        body["status"] = "healthy";
        body["service"] = "HostelOS REST API";
        body["bootstrapped"] = !backend.canRegisterInitialWarden();
        body["requiresCliSetup"] = backend.canRegisterInitialWarden();
        return makeJsonResponse(200, body);
    });
}

// =========================================================================
// 1. AUTHENTICATION & USER MANAGEMENT ROUTES
// =========================================================================

void HostelApiServer::registerAuthRoutes() {
    // Student self-registration (Warden setup intentionally excluded from HTTP)
    CROW_ROUTE(app, "/api/auth/register").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string name, rollNumber, password, preferredRoomId;
        if (!getRequiredString(body, "name", MAX_SHORT_TEXT_LEN, name, err) ||
            !getRequiredString(body, "rollNumber", MAX_SHORT_TEXT_LEN, rollNumber, err) ||
            !getRequiredPassword(body, "password", MAX_SHORT_TEXT_LEN, password, err) ||
            !getOptionalString(body, "preferredRoomId", MAX_SHORT_TEXT_LEN, preferredRoomId, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }

        std::string userId, studentId;
        BackendStatus st = backend.registerStudent(name, rollNumber, password, preferredRoomId,
                                                   userId, studentId, currentTime());
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue res;
        res["ok"] = true;
        res["message"] = st.message;
        res["userId"] = userId;
        res["studentId"] = studentId;
        res["approvalStatus"] = "Pending";
        return makeJsonResponse(201, res);
    });

    // Login: sets HttpOnly + SameSite=Lax session cookie and binds CSRF token
    CROW_ROUTE(app, "/api/auth/login").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string identifier, password;
        if (!getRequiredString(body, "identifier", MAX_SHORT_TEXT_LEN, identifier, err) ||
            !getRequiredPassword(body, "password", MAX_SHORT_TEXT_LEN, password, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }

        const std::time_t now = currentTime();
        constexpr std::time_t sessionTtl = 86400;
        AuthSession session;
        BackendStatus st = backend.login(identifier, password, session, now, sessionTtl);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }

        std::string csrfToken;
        if (!auth.issueCsrfForSession(session.token, csrfToken, err, now)) {
            backend.logout(session.token);
            return makeErrorResponse(500, "CSRF_ISSUE_FAILED", "Failed to initialize session CSRF token.");
        }

        PublicUserView userView;
        StudentProfile stuProfile;
        bool hasStu = false;
        BackendStatus profSt = backend.getOwnProfile(session.token, userView, stuProfile, hasStu, now);
        if (!profSt.ok) {
            auth.revokeSessionCsrf(session.token);
            backend.logout(session.token);
            return makeBackendErrorResponse(profSt);
        }

        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = "Login successful.";
        resBody["role"] = session.role;
        resBody["csrfToken"] = csrfToken;
        resBody["expiresAt"] = static_cast<long long>(session.expiresAt);
        resBody["expiresAtUtc"] = CsvUtils::formatIsoUtc(session.expiresAt);
        resBody["user"] = userToJson(userView);
        if (hasStu) {
            resBody["student"] = studentToJson(stuProfile);
        }

        crow::response res = makeJsonResponse(200, resBody);
        auth.attachAuthCookies(res, session.token, csrfToken, sessionTtl);
        return res;
    });

    CROW_ROUTE(app, "/api/auth/logout").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        if (!auth.authenticate(req, "", true, token, session, errRes, currentTime())) {
            return errRes;
        }
        backend.logout(token);
        auth.revokeSessionCsrf(token);

        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = "Logged out cleanly.";
        crow::response res = makeJsonResponse(200, resBody);
        auth.clearAuthCookies(res);
        return res;
    });

    CROW_ROUTE(app, "/api/me").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "", false, token, session, errRes, now)) {
            return errRes;
        }

        PublicUserView userView;
        StudentProfile stuProfile;
        bool hasStu = false;
        BackendStatus st = backend.getOwnProfile(token, userView, stuProfile, hasStu, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["user"] = userToJson(userView);
        resBody["hasStudent"] = hasStu;
        if (hasStu) {
            resBody["student"] = studentToJson(stuProfile);
        }
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/me").methods(crow::HTTPMethod::Patch)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string newName;
        if (!getRequiredString(body, "name", MAX_SHORT_TEXT_LEN, newName, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.updateOwnName(token, newName, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/me/password").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string currentPassword, newPassword;
        if (!getRequiredPassword(body, "currentPassword", MAX_SHORT_TEXT_LEN, currentPassword, err) ||
            !getRequiredPassword(body, "newPassword", MAX_SHORT_TEXT_LEN, newPassword, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.changePassword(token, currentPassword, newPassword, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/students").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        const char* statusParam = req.url_params.get("status");
        std::string statusFilter = statusParam ? trimCopy(statusParam) : "";
        if (!statusFilter.empty() && statusFilter != "pending" && statusFilter != "all") {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Query 'status' must be 'pending' or 'all'.");
        }

        std::vector<StudentProfile> profiles;
        BackendStatus st = (statusFilter == "pending")
            ? backend.getPendingStudents(token, profiles, now)
            : backend.getAllStudents(token, profiles, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue::list arr;
        for (const StudentProfile& p : profiles) {
            arr.push_back(studentToJson(p));
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["students"] = std::move(arr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/students/<string>/approval").methods(crow::HTTPMethod::Patch)(
        [this](const crow::request& req, const std::string& studentId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        if (trimCopy(studentId).empty()) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Student ID route parameter is required.");
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        bool approve = false;
        std::string allocateRoomId;
        if (!getRequiredBool(body, "approve", approve, err) ||
            !getOptionalString(body, "allocateRoomId", MAX_SHORT_TEXT_LEN, allocateRoomId, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        if (!approve && !allocateRoomId.empty()) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Cannot supply allocateRoomId when rejecting a student.");
        }

        std::string allocationId;
        BackendStatus st = backend.reviewStudentRegistration(token, trimCopy(studentId), approve,
                                                             allocateRoomId, allocationId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        resBody["allocationId"] = allocationId;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/users").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        std::vector<PublicUserView> users;
        BackendStatus st = backend.getAllUsers(token, users, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue::list arr;
        for (const PublicUserView& u : users) {
            arr.push_back(userToJson(u));
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["users"] = std::move(arr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/users/<string>/active").methods(crow::HTTPMethod::Patch)(
        [this](const crow::request& req, const std::string& targetUserId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        if (trimCopy(targetUserId).empty()) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Target user ID is required.");
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        bool active = false;
        if (!getRequiredBool(body, "active", active, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.setUserActive(token, trimCopy(targetUserId), active, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/wardens").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string name, password;
        if (!getRequiredString(body, "name", MAX_SHORT_TEXT_LEN, name, err) ||
            !getRequiredPassword(body, "password", MAX_SHORT_TEXT_LEN, password, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        std::string wardenId;
        BackendStatus st = backend.createWarden(token, name, password, wardenId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        resBody["wardenId"] = wardenId;
        return makeJsonResponse(201, resBody);
    });
}

// =========================================================================
// 2. COMPLAINT MANAGEMENT ROUTES
// =========================================================================

void HostelApiServer::registerComplaintRoutes() {
    CROW_ROUTE(app, "/api/complaints").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Student", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        if (body.has("safetyHazard") || body.has("priority")) {
            return makeErrorResponse(
                400, "VALIDATION_ERROR",
                "Students cannot manually set complaint priority or safetyHazard; urgency is determined automatically by backend rules.");
        }
        std::string category, issue, description;
        if (!getRequiredString(body, "category", MAX_SHORT_TEXT_LEN, category, err) ||
            !getRequiredString(body, "issue", MAX_SHORT_TEXT_LEN, issue, err) ||
            !getRequiredString(body, "description", MAX_LONG_TEXT_LEN, description, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }

        std::string complaintId;
        BackendStatus st = backend.submitComplaint(token, category, issue, description,
                                                   complaintId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }

        Complaint saved;
        std::vector<ComplaintEvent> hist;
        BackendStatus fetchSt = backend.findOwnComplaint(token, complaintId, saved, hist, now);
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        resBody["complaintId"] = complaintId;
        if (fetchSt.ok) {
            resBody["complaint"] = complaintToJson(saved, now, session.role);
        }
        return makeJsonResponse(201, resBody);
    });

    CROW_ROUTE(app, "/api/complaints").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "", false, token, session, errRes, now)) {
            return errRes;
        }

        const std::string cat = req.url_params.get("category") ? trimCopy(req.url_params.get("category")) : "";
        const std::string prio = req.url_params.get("priority") ? trimCopy(req.url_params.get("priority")) : "";
        const std::string statusF = req.url_params.get("status") ? trimCopy(req.url_params.get("status")) : "";
        const std::string dlF = req.url_params.get("deadlineState") ? trimCopy(req.url_params.get("deadlineState")) : "";

        if (!cat.empty() && !Complaint::isValidCategory(cat)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Invalid category filter.");
        }
        if (!prio.empty() && !Complaint::isValidPriority(prio)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Invalid priority filter.");
        }
        if (!statusF.empty() && !Complaint::isValidStatus(statusF)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Invalid status filter.");
        }
        if (!dlF.empty() && dlF != "On Track" && dlF != "Warning" &&
            dlF != "Escalated" && dlF != "Resolved") {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Invalid deadlineState filter.");
        }

        std::vector<Complaint> list;
        if (session.role == "Student") {
            BackendStatus st = backend.getOwnComplaints(token, list, now);
            if (!st.ok) {
                return makeBackendErrorResponse(st);
            }
        } else {
            BackendStatus st = backend.filterComplaints(token, cat, prio, statusF, dlF, list, now);
            if (!st.ok) {
                return makeBackendErrorResponse(st);
            }
        }

        crow::json::wvalue::list arr;
        for (const Complaint& c : list) {
            if (session.role == "Student") {
                if (!cat.empty() && c.getCategory() != cat) continue;
                if (!prio.empty() && c.getPriority() != prio) continue;
                if (!statusF.empty() && c.getStatus() != statusF) continue;
                if (!dlF.empty()) {
                    const std::string stateStr = c.getDeadlineState(now);
                    if (dlF == "Warning" && !c.isApproachingDeadline(now)) continue;
                    if (dlF == "Escalated" && !c.isEscalated(now)) continue;
                    if (dlF == "Resolved" && c.getStatus() != "Resolved") continue;
                    if (dlF == "On Track" && stateStr != "On Track") continue;
                }
            }
            arr.push_back(complaintToJson(c, now, session.role));
        }

        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["complaints"] = std::move(arr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/complaints/prioritized").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        std::vector<Complaint> pending, inProg;
        BackendStatus st = backend.getPrioritizedComplaints(token, pending, inProg, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue::list pArr, iArr;
        for (const Complaint& c : pending) pArr.push_back(complaintToJson(c, now, "Warden"));
        for (const Complaint& c : inProg) iArr.push_back(complaintToJson(c, now, "Warden"));

        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["pending"] = std::move(pArr);
        resBody["inProgress"] = std::move(iArr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/complaints/undo").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string reason;
        if (!getRequiredString(body, "reason", MAX_LONG_TEXT_LEN, reason, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        std::string undoneId;
        BackendStatus st = backend.undoComplaintStatusChange(token, reason, undoneId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        resBody["undoneComplaintId"] = undoneId;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/complaints/<string>").methods(crow::HTTPMethod::Get)(
        [this](const crow::request& req, const std::string& complaintId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "", false, token, session, errRes, now)) {
            return errRes;
        }
        const std::string cid = trimCopy(complaintId);
        if (cid.empty()) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Complaint ID is required.");
        }

        Complaint c;
        std::vector<ComplaintEvent> events;
        if (session.role == "Student") {
            BackendStatus st = backend.findOwnComplaint(token, cid, c, events, now);
            if (!st.ok) {
                return makeBackendErrorResponse(st);
            }
        } else {
            BackendStatus st = backend.findComplaintForWarden(token, cid, c, now);
            if (!st.ok) {
                return makeBackendErrorResponse(st);
            }
            BackendStatus hSt = backend.getComplaintHistory(token, cid, events, now);
            if (!hSt.ok) {
                return makeBackendErrorResponse(hSt);
            }
        }

        crow::json::wvalue::list evArr;
        for (const ComplaintEvent& ev : events) {
            evArr.push_back(complaintEventToJson(ev));
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["complaint"] = complaintToJson(c, now, session.role);
        resBody["history"] = std::move(evArr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/complaints/<string>/history").methods(crow::HTTPMethod::Get)(
        [this](const crow::request& req, const std::string& complaintId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "", false, token, session, errRes, now)) {
            return errRes;
        }
        const std::string cid = trimCopy(complaintId);
        if (cid.empty()) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Complaint ID is required.");
        }

        std::vector<ComplaintEvent> events;
        if (session.role == "Student") {
            Complaint c;
            BackendStatus st = backend.findOwnComplaint(token, cid, c, events, now);
            if (!st.ok) {
                return makeBackendErrorResponse(st);
            }
        } else {
            BackendStatus st = backend.getComplaintHistory(token, cid, events, now);
            if (!st.ok) {
                return makeBackendErrorResponse(st);
            }
        }

        crow::json::wvalue::list evArr;
        for (const ComplaintEvent& ev : events) {
            evArr.push_back(complaintEventToJson(ev));
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["events"] = std::move(evArr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/complaints/<string>/status").methods(crow::HTTPMethod::Patch)(
        [this](const crow::request& req, const std::string& complaintId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string newStatus, resolutionNotes;
        if (!getRequiredString(body, "status", MAX_SHORT_TEXT_LEN, newStatus, err) ||
            !getOptionalString(body, "resolutionNotes", MAX_LONG_TEXT_LEN, resolutionNotes, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.updateComplaintStatus(token, trimCopy(complaintId),
                                                         newStatus, resolutionNotes, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/complaints/<string>/priority").methods(crow::HTTPMethod::Patch)(
        [this](const crow::request& req, const std::string& complaintId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string newPriority, reason;
        if (!getRequiredString(body, "priority", MAX_SHORT_TEXT_LEN, newPriority, err) ||
            !getRequiredString(body, "reason", MAX_LONG_TEXT_LEN, reason, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.overrideComplaintPriority(token, trimCopy(complaintId),
                                                             newPriority, reason, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });
}

// =========================================================================
// 3. ROOM MANAGEMENT ROUTES
// =========================================================================

void HostelApiServer::registerRoomRoutes() {
    CROW_ROUTE(app, "/api/blocks").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        std::vector<HostelBlock> blocks;
        BackendStatus st = backend.getAllBlocks(token, blocks, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue::list arr;
        for (const HostelBlock& b : blocks) arr.push_back(blockToJson(b));
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["blocks"] = std::move(arr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/blocks").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string name;
        if (!getRequiredString(body, "name", MAX_SHORT_TEXT_LEN, name, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        std::string blockId;
        BackendStatus st = backend.createBlock(token, name, blockId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        resBody["blockId"] = blockId;
        return makeJsonResponse(201, resBody);
    });

    CROW_ROUTE(app, "/api/blocks/<string>/node").methods(crow::HTTPMethod::Patch)(
        [this](const crow::request& req, const std::string& blockId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string nodeId;
        if (!getOptionalString(body, "nodeId", MAX_SHORT_TEXT_LEN, nodeId, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.linkBlockToCampusNode(token, trimCopy(blockId), nodeId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/blocks/<string>/active").methods(crow::HTTPMethod::Patch)(
        [this](const crow::request& req, const std::string& blockId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        bool active = false;
        if (!getRequiredBool(body, "active", active, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.setBlockActive(token, trimCopy(blockId), active, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/rooms").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "", false, token, session, errRes, now)) {
            return errRes;
        }

        bool onlyAvailable = false;
        int minCapacity = 0;
        std::string err;
        if (!parseQueryBool(req.url_params, "onlyAvailable", false, onlyAvailable, err) ||
            !parseQueryInt(req.url_params, "minCapacity", 0, minCapacity, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        if (minCapacity < 0) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Query 'minCapacity' cannot be negative.");
        }
        const std::string blockFilter = req.url_params.get("block") ? trimCopy(req.url_params.get("block")) : "";
        const std::string roomFilter = req.url_params.get("roomNumber") ? trimCopy(req.url_params.get("roomNumber")) : "";
        const std::string viewMode = req.url_params.get("view") ? trimCopy(req.url_params.get("view")) : "";

        crow::json::wvalue resBody;
        resBody["ok"] = true;
        if (session.role == "Student" || viewMode == "public") {
            std::vector<RoomAvailabilityView> rooms;
            BackendStatus st = backend.getPublicRooms(token, onlyAvailable, blockFilter, roomFilter,
                                                      minCapacity, rooms, now);
            if (!st.ok) {
                return makeBackendErrorResponse(st);
            }
            crow::json::wvalue::list arr;
            for (const RoomAvailabilityView& r : rooms) arr.push_back(roomAvailabilityToJson(r));
            resBody["view"] = "public";
            resBody["rooms"] = std::move(arr);
        } else {
            std::vector<Room> rooms;
            BackendStatus st = backend.getAllRoomsForWarden(token, onlyAvailable, blockFilter, roomFilter,
                                                            minCapacity, rooms, now);
            if (!st.ok) {
                return makeBackendErrorResponse(st);
            }
            crow::json::wvalue::list arr;
            for (const Room& r : rooms) arr.push_back(roomWardenToJson(r));
            resBody["view"] = "warden";
            resBody["rooms"] = std::move(arr);
        }
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/rooms/my").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Student", false, token, session, errRes, now)) {
            return errRes;
        }
        bool hasRoom = false;
        std::string roomDisplay, roomId, blockNodeId;
        BackendStatus st = backend.getOwnActiveRoomDisplay(token, hasRoom, roomDisplay, roomId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        BackendStatus nodeSt = backend.getOwnActiveRoomBlockNodeId(token, blockNodeId, now);
        if (!nodeSt.ok) {
            return makeBackendErrorResponse(nodeSt);
        }
        std::vector<RoomAllocation> allocs;
        std::vector<RoomTransferRequest> trfs;
        BackendStatus hSt = backend.getOwnRoomHistory(token, allocs, trfs, now);
        if (!hSt.ok) {
            return makeBackendErrorResponse(hSt);
        }
        crow::json::wvalue::list allocArr, trfArr;
        for (const RoomAllocation& a : allocs) allocArr.push_back(allocationToJson(a));
        for (const RoomTransferRequest& t : trfs) trfArr.push_back(transferToJson(t));

        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["hasRoom"] = hasRoom;
        resBody["roomDisplay"] = roomDisplay;
        resBody["roomId"] = roomId;
        resBody["blockNodeId"] = blockNodeId;
        resBody["allocations"] = std::move(allocArr);
        resBody["transfers"] = std::move(trfArr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/rooms").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string blockId, roomNumber;
        int capacity = 0;
        if (!getRequiredString(body, "blockId", MAX_SHORT_TEXT_LEN, blockId, err) ||
            !getRequiredString(body, "roomNumber", MAX_SHORT_TEXT_LEN, roomNumber, err) ||
            !getRequiredInt(body, "capacity", capacity, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        std::string roomId;
        BackendStatus st = backend.createRoom(token, blockId, roomNumber, capacity, roomId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        resBody["roomId"] = roomId;
        return makeJsonResponse(201, resBody);
    });

    CROW_ROUTE(app, "/api/rooms/<string>").methods(crow::HTTPMethod::Patch)(
        [this](const crow::request& req, const std::string& roomId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        const std::string rid = trimCopy(roomId);
        if (rid.empty()) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Room ID is required.");
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        bool hasCap = body.has("capacity");
        bool hasNum = body.has("roomNumber");
        bool hasAct = body.has("active");
        int fieldCount = (hasCap ? 1 : 0) + (hasNum ? 1 : 0) + (hasAct ? 1 : 0);
        if (fieldCount != 1) {
            return makeErrorResponse(400, "VALIDATION_ERROR",
                                     "Supply exactly one editable field per request (capacity, roomNumber, or active).");
        }

        if (hasCap) {
            int newCap = 0;
            if (!getRequiredInt(body, "capacity", newCap, err)) {
                return makeErrorResponse(400, "VALIDATION_ERROR", err);
            }
            BackendStatus st = backend.updateRoomCapacity(token, rid, newCap, now);
            if (!st.ok) return makeBackendErrorResponse(st);
        } else if (hasNum) {
            std::string newNum;
            if (!getRequiredString(body, "roomNumber", MAX_SHORT_TEXT_LEN, newNum, err)) {
                return makeErrorResponse(400, "VALIDATION_ERROR", err);
            }
            BackendStatus st = backend.updateRoomNumber(token, rid, newNum, now);
            if (!st.ok) return makeBackendErrorResponse(st);
        } else {
            bool newAct = false;
            if (!getRequiredBool(body, "active", newAct, err)) {
                return makeErrorResponse(400, "VALIDATION_ERROR", err);
            }
            BackendStatus st = backend.setRoomActive(token, rid, newAct, now);
            if (!st.ok) return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = "Room updated.";
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/allocations").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string studentId, roomId;
        if (!getRequiredString(body, "studentId", MAX_SHORT_TEXT_LEN, studentId, err) ||
            !getRequiredString(body, "roomId", MAX_SHORT_TEXT_LEN, roomId, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        std::string allocationId;
        BackendStatus st = backend.allocateStudent(token, studentId, roomId, allocationId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        resBody["allocationId"] = allocationId;
        return makeJsonResponse(201, resBody);
    });

    CROW_ROUTE(app, "/api/allocations/<string>").methods(crow::HTTPMethod::Delete)(
        [this](const crow::request& req, const std::string& studentId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        if (trimCopy(studentId).empty()) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Student ID is required.");
        }
        BackendStatus st = backend.vacateStudent(token, trimCopy(studentId), now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/allocations/history").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        std::vector<RoomAllocation> allocs;
        std::vector<RoomTransferRequest> trfs;
        BackendStatus st = backend.getRoomAuditHistory(token, allocs, trfs, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue::list aArr, tArr;
        for (const RoomAllocation& a : allocs) aArr.push_back(allocationToJson(a));
        for (const RoomTransferRequest& t : trfs) tArr.push_back(transferToJson(t));

        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["allocations"] = std::move(aArr);
        resBody["transfers"] = std::move(tArr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/transfers").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "", false, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::wvalue::list arr;
        if (session.role == "Student") {
            std::vector<RoomAllocation> allocs;
            std::vector<RoomTransferRequest> trfs;
            BackendStatus st = backend.getOwnRoomHistory(token, allocs, trfs, now);
            if (!st.ok) return makeBackendErrorResponse(st);
            for (const RoomTransferRequest& t : trfs) arr.push_back(transferToJson(t));
        } else {
            const std::string statusParam = req.url_params.get("status") ? trimCopy(req.url_params.get("status")) : "pending";
            if (statusParam == "all") {
                std::vector<RoomAllocation> allocs;
                std::vector<RoomTransferRequest> trfs;
                BackendStatus st = backend.getRoomAuditHistory(token, allocs, trfs, now);
                if (!st.ok) return makeBackendErrorResponse(st);
                for (const RoomTransferRequest& t : trfs) arr.push_back(transferToJson(t));
            } else if (statusParam == "pending") {
                std::vector<RoomTransferRequest> trfs;
                BackendStatus st = backend.getPendingTransfers(token, trfs, now);
                if (!st.ok) return makeBackendErrorResponse(st);
                for (const RoomTransferRequest& t : trfs) arr.push_back(transferToJson(t));
            } else {
                return makeErrorResponse(400, "VALIDATION_ERROR", "Query 'status' must be 'pending' or 'all'.");
            }
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["transfers"] = std::move(arr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/transfers").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Student", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string toRoomId, reason;
        if (!getRequiredString(body, "toRoomId", MAX_SHORT_TEXT_LEN, toRoomId, err) ||
            !getRequiredString(body, "reason", MAX_LONG_TEXT_LEN, reason, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        std::string transferId;
        BackendStatus st = backend.requestRoomTransfer(token, toRoomId, reason, transferId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        resBody["transferId"] = transferId;
        return makeJsonResponse(201, resBody);
    });

    CROW_ROUTE(app, "/api/transfers/<string>/decision").methods(crow::HTTPMethod::Patch)(
        [this](const crow::request& req, const std::string& transferId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        bool approve = false;
        std::string note;
        if (!getRequiredBool(body, "approve", approve, err) ||
            !getOptionalString(body, "note", MAX_LONG_TEXT_LEN, note, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.decideTransfer(token, trimCopy(transferId), approve, note, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });
}

// =========================================================================
// 4. MESS MANAGEMENT ROUTES
// =========================================================================

void HostelApiServer::registerMessRoutes() {
    CROW_ROUTE(app, "/api/mess/menu").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "", false, token, session, errRes, now)) {
            return errRes;
        }
        const std::string weekday = req.url_params.get("weekday") ? trimCopy(req.url_params.get("weekday")) : "";
        if (!weekday.empty() && !MessMenuEntry::isValidWeekday(weekday)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Invalid weekday filter.");
        }
        std::vector<MessMenuEntry> menu;
        std::vector<MealDeadline> deadlines;
        BackendStatus st = backend.getWeeklyMenu(token, weekday, menu, deadlines, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue::list mArr, dArr;
        for (const MessMenuEntry& e : menu) mArr.push_back(menuEntryToJson(e));
        for (const MealDeadline& d : deadlines) dArr.push_back(deadlineToJson(d));

        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["timezone"] = "Asia/Kolkata";
        resBody["timezoneOffsetMinutes"] = backend.getMessTimezoneOffsetMinutes();
        resBody["menu"] = std::move(mArr);
        resBody["deadlines"] = std::move(dArr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/mess/menu").methods(crow::HTTPMethod::Put)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string weekday, meal, menuText;
        bool enabled = false;
        if (!getRequiredString(body, "weekday", MAX_SHORT_TEXT_LEN, weekday, err) ||
            !getRequiredString(body, "meal", MAX_SHORT_TEXT_LEN, meal, err) ||
            !getRequiredString(body, "menuText", MAX_LONG_TEXT_LEN, menuText, err) ||
            !getRequiredBool(body, "enabled", enabled, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.updateMenuEntry(token, weekday, meal, menuText, enabled, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/mess/deadlines").methods(crow::HTTPMethod::Put)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string meal, cutoffTime, serviceTime;
        int dayOffset = 0;
        if (!getRequiredString(body, "meal", MAX_SHORT_TEXT_LEN, meal, err) ||
            !getRequiredString(body, "cutoffTime", MAX_SHORT_TEXT_LEN, cutoffTime, err) ||
            !getRequiredInt(body, "dayOffset", dayOffset, err) ||
            !getRequiredString(body, "serviceTime", MAX_SHORT_TEXT_LEN, serviceTime, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.updateMealDeadline(token, meal, cutoffTime, dayOffset, serviceTime, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/mess/preferences").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Student", false, token, session, errRes, now)) {
            return errRes;
        }
        std::vector<MealPreference> prefs;
        BackendStatus st = backend.getOwnMealPreferences(token, prefs, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue::list arr;
        for (const MealPreference& p : prefs) arr.push_back(mealPrefToJson(p));
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["preferences"] = std::move(arr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/mess/preferences").methods(crow::HTTPMethod::Put)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Student", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string mealDate, meal;
        bool attending = false;
        if (!getRequiredString(body, "mealDate", MAX_SHORT_TEXT_LEN, mealDate, err) ||
            !getRequiredString(body, "meal", MAX_SHORT_TEXT_LEN, meal, err) ||
            !getRequiredBool(body, "attending", attending, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = attending
            ? backend.cancelMealOptOut(token, mealDate, meal, now)
            : backend.optOutMeal(token, mealDate, meal, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/mess/preferences/opt-out").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Student", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string mealDate, meal;
        if (!getRequiredString(body, "mealDate", MAX_SHORT_TEXT_LEN, mealDate, err) ||
            !getRequiredString(body, "meal", MAX_SHORT_TEXT_LEN, meal, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.optOutMeal(token, mealDate, meal, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/mess/preferences/opt-out").methods(crow::HTTPMethod::Delete)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Student", true, token, session, errRes, now)) {
            return errRes;
        }
        std::string mealDate = req.url_params.get("mealDate") ? trimCopy(req.url_params.get("mealDate")) : "";
        std::string meal = req.url_params.get("meal") ? trimCopy(req.url_params.get("meal")) : "";
        if (mealDate.empty() || meal.empty()) {
            crow::json::rvalue body;
            int status = 400;
            std::string err;
            if (!parseJsonBody(req, body, status, err) ||
                !getRequiredString(body, "mealDate", MAX_SHORT_TEXT_LEN, mealDate, err) ||
                !getRequiredString(body, "meal", MAX_SHORT_TEXT_LEN, meal, err)) {
                return makeErrorResponse(400, "VALIDATION_ERROR", "Provide mealDate and meal as query params or JSON.");
            }
        }
        BackendStatus st = backend.cancelMealOptOut(token, mealDate, meal, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/mess/demand").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        const std::string mealDate = req.url_params.get("date") ? trimCopy(req.url_params.get("date")) : "";
        const std::string meal = req.url_params.get("meal") ? trimCopy(req.url_params.get("meal")) : "";
        if (mealDate.empty() || meal.empty()) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Query parameters 'date' and 'meal' are required.");
        }
        MealDemandSummary summary;
        BackendStatus st = backend.getMealDemandSummary(token, mealDate, meal, summary, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["summary"] = mealDemandToJson(summary);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/mess/counts").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        const std::string fromDate = req.url_params.get("fromDate") ? trimCopy(req.url_params.get("fromDate")) : "";
        const std::string toDate = req.url_params.get("toDate") ? trimCopy(req.url_params.get("toDate")) : "";
        const std::string mealFilter = req.url_params.get("meal") ? trimCopy(req.url_params.get("meal")) : "";
        const std::string fmt = req.url_params.get("format") ? trimCopy(req.url_params.get("format")) : "json";

        std::string err;
        if (!isValidDateFilterRange(fromDate, toDate, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        if (!mealFilter.empty() && !MessMenuEntry::isValidMeal(mealFilter)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Invalid meal filter.");
        }
        if (fmt != "json" && fmt != "csv") {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Query 'format' must be 'json' or 'csv'.");
        }

        std::vector<MealCountRecord> counts;
        std::string csvExport;
        BackendStatus st = backend.getFinalizedMealCounts(token, fromDate, toDate, mealFilter,
                                                          counts, csvExport, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        if (fmt == "csv") {
            return makeCsvDownloadResponse("meal_counts_report.csv", csvExport);
        }

        crow::json::wvalue::list arr;
        for (const MealCountRecord& r : counts) arr.push_back(mealCountToJson(r));
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["note"] = "Finalized planned demand counts at meal cutoff (not actual consumption).";
        resBody["counts"] = std::move(arr);
        resBody["csv"] = csvExport;
        return makeJsonResponse(200, resBody);
    });
}

// =========================================================================
// 5. LEAVE MANAGEMENT ROUTES
// =========================================================================

void HostelApiServer::registerLeaveRoutes() {
    CROW_ROUTE(app, "/api/leaves").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "", false, token, session, errRes, now)) {
            return errRes;
        }
        const std::string statusF = req.url_params.get("status") ? trimCopy(req.url_params.get("status")) : "";
        if (!statusF.empty() && !LeaveRequest::isValidStatus(statusF)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Invalid leave status filter.");
        }
        std::time_t fromAt = 0, toAt = 0;
        std::string err;
        if (!parseQueryTimestamp(req.url_params, "fromAt", 0, fromAt, err) ||
            !parseQueryTimestamp(req.url_params, "toAt", 0, toAt, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        if (fromAt > 0 && toAt > 0 && fromAt > toAt) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "'fromAt' cannot be later than 'toAt'.");
        }

        std::vector<LeaveRequest> leaves;
        if (session.role == "Student") {
            BackendStatus st = backend.getOwnLeaves(token, leaves, now);
            if (!st.ok) return makeBackendErrorResponse(st);
        } else {
            const std::string scope = req.url_params.get("scope") ? trimCopy(req.url_params.get("scope")) : "all";
            BackendStatus st;
            if (scope == "pending") {
                st = backend.getPendingLeavesFifo(token, leaves, now);
            } else if (scope == "active") {
                st = backend.getScheduledActiveLeaves(token, leaves, now);
            } else if (scope == "all") {
                st = backend.getAllLeaves(token, statusF, leaves, now);
            } else {
                return makeErrorResponse(400, "VALIDATION_ERROR", "Query 'scope' must be 'pending', 'active', or 'all'.");
            }
            if (!st.ok) return makeBackendErrorResponse(st);
        }

        crow::json::wvalue::list arr;
        for (const LeaveRequest& l : leaves) {
            if (!statusF.empty() && l.getStatus() != statusF) continue;
            if (fromAt > 0 && l.getReturnAt() <= fromAt) continue;
            if (toAt > 0 && l.getDepartureAt() >= toAt) continue;
            arr.push_back(leaveToJson(l));
        }

        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["leaves"] = std::move(arr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/leaves/<string>").methods(crow::HTTPMethod::Get)(
        [this](const crow::request& req, const std::string& leaveId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Student", false, token, session, errRes, now)) {
            return errRes;
        }
        LeaveRequest leave;
        BackendStatus st = backend.findOwnLeave(token, trimCopy(leaveId), leave, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["leave"] = leaveToJson(leave);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/leaves").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Student", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::time_t departureAt = 0, returnAt = 0;
        std::string reason;
        if (!parseTimestampField(body, "departureAt", true, 0, departureAt, err) ||
            !parseTimestampField(body, "returnAt", true, 0, returnAt, err) ||
            !getRequiredString(body, "reason", MAX_LONG_TEXT_LEN, reason, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        std::string leaveId;
        BackendStatus st = backend.submitLeave(token, departureAt, returnAt, reason, leaveId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        resBody["leaveId"] = leaveId;
        return makeJsonResponse(201, resBody);
    });

    CROW_ROUTE(app, "/api/leaves/<string>").methods(crow::HTTPMethod::Patch)(
        [this](const crow::request& req, const std::string& leaveId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Student", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::time_t departureAt = 0, returnAt = 0;
        std::string reason;
        if (!parseTimestampField(body, "departureAt", true, 0, departureAt, err) ||
            !parseTimestampField(body, "returnAt", true, 0, returnAt, err) ||
            !getRequiredString(body, "reason", MAX_LONG_TEXT_LEN, reason, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.editPendingLeave(token, trimCopy(leaveId), departureAt, returnAt, reason, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/leaves/<string>").methods(crow::HTTPMethod::Delete)(
        [this](const crow::request& req, const std::string& leaveId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Student", true, token, session, errRes, now)) {
            return errRes;
        }
        BackendStatus st = backend.cancelLeave(token, trimCopy(leaveId), now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/leaves/<string>/decision").methods(crow::HTTPMethod::Patch)(
        [this](const crow::request& req, const std::string& leaveId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        bool approve = false;
        std::string note;
        if (!getRequiredBool(body, "approve", approve, err) ||
            !getOptionalString(body, "note", MAX_LONG_TEXT_LEN, note, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.decideLeave(token, trimCopy(leaveId), approve, note, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });
}

// =========================================================================
// 6. CAMPUS ROUTE OPTIMIZATION ROUTES (READ: AUTH; WRITE/COMPLAINT: WARDEN)
// =========================================================================

void HostelApiServer::registerCampusRoutes() {
    CROW_ROUTE(app, "/api/campus").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "", false, token, session, errRes, now)) {
            return errRes;
        }
        std::vector<CampusNode> nodes;
        std::vector<CampusEdge> edges;
        BackendStatus st = backend.getCampusGraph(token, nodes, edges, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue::list nArr, eArr;
        for (const CampusNode& n : nodes) nArr.push_back(campusNodeToJson(n));
        for (const CampusEdge& e : edges) eArr.push_back(campusEdgeToJson(e));

        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["nodes"] = std::move(nArr);
        resBody["edges"] = std::move(eArr);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/campus/nodes").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string name, type;
        if (!getRequiredString(body, "name", MAX_SHORT_TEXT_LEN, name, err) ||
            !getRequiredString(body, "type", MAX_SHORT_TEXT_LEN, type, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        std::string nodeId;
        BackendStatus st = backend.addCampusNode(token, name, type, nodeId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        resBody["nodeId"] = nodeId;
        return makeJsonResponse(201, resBody);
    });

    CROW_ROUTE(app, "/api/campus/nodes/<string>").methods(crow::HTTPMethod::Patch)(
        [this](const crow::request& req, const std::string& nodeId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string name, type;
        if (!getRequiredString(body, "name", MAX_SHORT_TEXT_LEN, name, err) ||
            !getRequiredString(body, "type", MAX_SHORT_TEXT_LEN, type, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.updateCampusNode(token, trimCopy(nodeId), name, type, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/campus/nodes/<string>").methods(crow::HTTPMethod::Delete)(
        [this](const crow::request& req, const std::string& nodeId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        BackendStatus st = backend.removeCampusNode(token, trimCopy(nodeId), now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/campus/edges").methods(crow::HTTPMethod::Post)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string fromNodeId, toNodeId;
        long long distanceMetres = 0;
        if (!getRequiredString(body, "fromNodeId", MAX_SHORT_TEXT_LEN, fromNodeId, err) ||
            !getRequiredString(body, "toNodeId", MAX_SHORT_TEXT_LEN, toNodeId, err) ||
            !getRequiredInt64(body, "distanceMetres", distanceMetres, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.addCampusEdge(token, fromNodeId, toNodeId, distanceMetres, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(201, resBody);
    });

    CROW_ROUTE(app, "/api/campus/edges").methods(crow::HTTPMethod::Patch)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        crow::json::rvalue body;
        int status = 400;
        std::string err;
        if (!parseJsonBody(req, body, status, err)) {
            return makeErrorResponse(status, "", err);
        }
        std::string fromNodeId, toNodeId;
        long long distanceMetres = 0;
        if (!getRequiredString(body, "fromNodeId", MAX_SHORT_TEXT_LEN, fromNodeId, err) ||
            !getRequiredString(body, "toNodeId", MAX_SHORT_TEXT_LEN, toNodeId, err) ||
            !getRequiredInt64(body, "distanceMetres", distanceMetres, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        BackendStatus st = backend.updateCampusEdge(token, fromNodeId, toNodeId, distanceMetres, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/campus/edges").methods(crow::HTTPMethod::Delete)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", true, token, session, errRes, now)) {
            return errRes;
        }
        std::string fromNodeId = req.url_params.get("from") ? trimCopy(req.url_params.get("from")) : "";
        std::string toNodeId = req.url_params.get("to") ? trimCopy(req.url_params.get("to")) : "";
        if (fromNodeId.empty() || toNodeId.empty()) {
            crow::json::rvalue body;
            int status = 400;
            std::string err;
            if (!parseJsonBody(req, body, status, err) ||
                !getRequiredString(body, "fromNodeId", MAX_SHORT_TEXT_LEN, fromNodeId, err) ||
                !getRequiredString(body, "toNodeId", MAX_SHORT_TEXT_LEN, toNodeId, err)) {
                return makeErrorResponse(400, "VALIDATION_ERROR", "Provide 'from'/'to' query params or JSON body.");
            }
        }
        BackendStatus st = backend.removeCampusEdge(token, fromNodeId, toNodeId, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["message"] = st.message;
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/routes").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "", false, token, session, errRes, now)) {
            return errRes;
        }
        const std::string fromId = req.url_params.get("from") ? trimCopy(req.url_params.get("from")) : "";
        const std::string toId = req.url_params.get("to") ? trimCopy(req.url_params.get("to")) : "";
        if (fromId.empty() || toId.empty()) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Query parameters 'from' and 'to' are required.");
        }
        ShortestPathResult route;
        BackendStatus st = backend.findShortestRoute(token, fromId, toId, route, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["route"] = shortestPathToJson(route);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/routes/complaint/<string>").methods(crow::HTTPMethod::Get)(
        [this](const crow::request& req, const std::string& complaintId) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        const std::string fromId = req.url_params.get("from") ? trimCopy(req.url_params.get("from")) : "";
        if (fromId.empty()) {
            return makeErrorResponse(400, "VALIDATION_ERROR", "Query parameter 'from' (maintenance node ID) is required.");
        }
        ShortestPathResult route;
        BackendStatus st = backend.findRouteToComplaintBlock(token, fromId, trimCopy(complaintId), route, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["route"] = shortestPathToJson(route);
        return makeJsonResponse(200, resBody);
    });
}

// =========================================================================
// 7. ANALYTICS & CSV EXPORT ROUTES (WARDEN ONLY)
// =========================================================================

void HostelApiServer::registerAnalyticsRoutes() {
    // Shared query validators reused across both JSON report and CSV export endpoints (M-1)
    auto parseComplaintFilters = [](const crow::query_string& params,
                                    std::time_t& outFromAt,
                                    std::time_t& outToAt,
                                    std::string& outCat,
                                    std::string& outPrio,
                                    std::string& outBlock,
                                    std::string& outErr) -> bool {
        outFromAt = 0;
        outToAt = 0;
        if (!parseQueryTimestamp(params, "fromAt", 0, outFromAt, outErr) ||
            !parseQueryTimestamp(params, "toAt", 0, outToAt, outErr)) {
            return false;
        }
        if (outFromAt > 0 && outToAt > 0 && outFromAt > outToAt) {
            outErr = "'fromAt' cannot be later than 'toAt'.";
            return false;
        }
        outCat = params.get("category") ? trimCopy(params.get("category")) : "";
        outPrio = params.get("priority") ? trimCopy(params.get("priority")) : "";
        outBlock = params.get("block") ? trimCopy(params.get("block")) : "";
        if (!outCat.empty() && !Complaint::isValidCategory(outCat)) {
            outErr = "Invalid category filter.";
            return false;
        }
        if (!outPrio.empty() && !Complaint::isValidPriority(outPrio)) {
            outErr = "Invalid priority filter.";
            return false;
        }
        return true;
    };

    auto parseLeaveFilters = [](const crow::query_string& params,
                                std::time_t& outFromAt,
                                std::time_t& outToAt,
                                std::string& outErr) -> bool {
        outFromAt = 0;
        outToAt = 0;
        if (!parseQueryTimestamp(params, "fromAt", 0, outFromAt, outErr) ||
            !parseQueryTimestamp(params, "toAt", 0, outToAt, outErr)) {
            return false;
        }
        if (outFromAt > 0 && outToAt > 0 && outFromAt > outToAt) {
            outErr = "'fromAt' cannot be later than 'toAt'.";
            return false;
        }
        return true;
    };

    CROW_ROUTE(app, "/api/reports/overview").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        HostelOverview ov;
        BackendStatus st = backend.getHostelOverview(token, ov, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["overview"] = hostelOverviewToJson(ov);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/reports/complaints").methods(crow::HTTPMethod::Get)([this, parseComplaintFilters](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        std::time_t fromAt = 0, toAt = 0;
        std::string cat, prio, block, err;
        if (!parseComplaintFilters(req.url_params, fromAt, toAt, cat, prio, block, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }

        ComplaintAnalytics stats;
        BackendStatus st = backend.getComplaintAnalytics(token, fromAt, toAt, cat, prio, block, stats, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["report"] = complaintAnalyticsToJson(stats);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/reports/rooms").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        RoomAnalytics stats;
        BackendStatus st = backend.getRoomAnalytics(token, stats, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["report"] = roomAnalyticsToJson(stats);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/reports/mess").methods(crow::HTTPMethod::Get)([this](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        const std::string fromDate = req.url_params.get("fromDate") ? trimCopy(req.url_params.get("fromDate")) : "";
        const std::string toDate = req.url_params.get("toDate") ? trimCopy(req.url_params.get("toDate")) : "";
        std::string err;
        if (!isValidRequiredMessAnalyticsRange(fromDate, toDate, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        MessAnalytics stats;
        BackendStatus st = backend.getMessAnalytics(token, fromDate, toDate, stats, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["report"] = messAnalyticsToJson(stats);
        return makeJsonResponse(200, resBody);
    });

    CROW_ROUTE(app, "/api/reports/leaves").methods(crow::HTTPMethod::Get)([this, parseLeaveFilters](const crow::request& req) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        std::time_t fromAt = 0, toAt = 0;
        std::string err;
        if (!parseLeaveFilters(req.url_params, fromAt, toAt, err)) {
            return makeErrorResponse(400, "VALIDATION_ERROR", err);
        }
        LeaveAnalytics stats;
        BackendStatus st = backend.getLeaveAnalytics(token, fromAt, toAt, stats, now);
        if (!st.ok) {
            return makeBackendErrorResponse(st);
        }
        crow::json::wvalue resBody;
        resBody["ok"] = true;
        resBody["report"] = leaveAnalyticsToJson(stats);
        return makeJsonResponse(200, resBody);
    });

    // Server-computed authoritative CSV exports (never trusting client-submitted metrics)
    CROW_ROUTE(app, "/api/reports/export/<string>").methods(crow::HTTPMethod::Get)(
        [this, parseComplaintFilters, parseLeaveFilters](const crow::request& req, const std::string& reportType) {
        std::string token;
        AuthSession session;
        crow::response errRes;
        const std::time_t now = currentTime();
        if (!auth.authenticate(req, "Warden", false, token, session, errRes, now)) {
            return errRes;
        }
        const std::string kind = trimCopy(reportType);
        std::string csvOut;

        if (kind == "overview") {
            HostelOverview ov;
            BackendStatus st = backend.getHostelOverview(token, ov, now);
            if (!st.ok) return makeBackendErrorResponse(st);
            BackendStatus exp = backend.exportHostelOverviewCsv(token, ov, csvOut, now);
            if (!exp.ok) return makeBackendErrorResponse(exp);
            return makeCsvDownloadResponse("hostel_overview.csv", csvOut);
        }
        if (kind == "complaints") {
            std::time_t fromAt = 0, toAt = 0;
            std::string cat, prio, block, err;
            if (!parseComplaintFilters(req.url_params, fromAt, toAt, cat, prio, block, err)) {
                return makeErrorResponse(400, "VALIDATION_ERROR", err);
            }
            ComplaintAnalytics stats;
            BackendStatus st = backend.getComplaintAnalytics(token, fromAt, toAt, cat, prio, block, stats, now);
            if (!st.ok) return makeBackendErrorResponse(st);
            BackendStatus exp = backend.exportComplaintAnalyticsCsv(token, stats, csvOut, now);
            if (!exp.ok) return makeBackendErrorResponse(exp);
            return makeCsvDownloadResponse("complaint_analytics.csv", csvOut);
        }
        if (kind == "rooms") {
            RoomAnalytics stats;
            BackendStatus st = backend.getRoomAnalytics(token, stats, now);
            if (!st.ok) return makeBackendErrorResponse(st);
            BackendStatus exp = backend.exportRoomAnalyticsCsv(token, stats, csvOut, now);
            if (!exp.ok) return makeBackendErrorResponse(exp);
            return makeCsvDownloadResponse("room_analytics.csv", csvOut);
        }
        if (kind == "mess") {
            const std::string fromDate = req.url_params.get("fromDate") ? trimCopy(req.url_params.get("fromDate")) : "";
            const std::string toDate = req.url_params.get("toDate") ? trimCopy(req.url_params.get("toDate")) : "";
            std::string err;
            if (!isValidRequiredMessAnalyticsRange(fromDate, toDate, err)) {
                return makeErrorResponse(400, "VALIDATION_ERROR", err);
            }
            MessAnalytics stats;
            BackendStatus st = backend.getMessAnalytics(token, fromDate, toDate, stats, now);
            if (!st.ok) return makeBackendErrorResponse(st);
            BackendStatus exp = backend.exportMessAnalyticsCsv(token, stats, csvOut, now);
            if (!exp.ok) return makeBackendErrorResponse(exp);
            return makeCsvDownloadResponse("mess_analytics.csv", csvOut);
        }
        if (kind == "leaves") {
            std::time_t fromAt = 0, toAt = 0;
            std::string err;
            if (!parseLeaveFilters(req.url_params, fromAt, toAt, err)) {
                return makeErrorResponse(400, "VALIDATION_ERROR", err);
            }
            LeaveAnalytics stats;
            BackendStatus st = backend.getLeaveAnalytics(token, fromAt, toAt, stats, now);
            if (!st.ok) return makeBackendErrorResponse(st);
            BackendStatus exp = backend.exportLeaveAnalyticsCsv(token, stats, csvOut, now);
            if (!exp.ok) return makeBackendErrorResponse(exp);
            return makeCsvDownloadResponse("leave_analytics.csv", csvOut);
        }
        return makeErrorResponse(400, "VALIDATION_ERROR",
                                 "Invalid export type. Allowed: overview, complaints, rooms, mess, leaves.");
    });
}

// =========================================================================
// CATCHALL (CORS PREFLIGHT + STRUCTURED 404)
// =========================================================================

void HostelApiServer::registerCatchallRoute() {
    CROW_CATCHALL_ROUTE(app)([this](const crow::request& req, crow::response& res) {
        if (req.method == crow::HTTPMethod::Options) {
            crow::response errRes;
            if (!auth.validateOriginForRequest(req, errRes)) {
                res = std::move(errRes);
                res.end();
                return;
            }
            res.code = 204;
            auth.applyCorsHeaders(req, res);
            res.end();
            return;
        }
        if (res.code == 405) {
            res = makeErrorResponse(405, "METHOD_NOT_ALLOWED", "HTTP method not allowed for this endpoint.");
        } else {
            res = makeErrorResponse(404, "NOT_FOUND", "API endpoint not found.");
        }
        auth.applyCorsHeaders(req, res);
        res.end();
    });
}

} // namespace api
