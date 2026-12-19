#ifndef AUTH_MIDDLEWARE_H
#define AUTH_MIDDLEWARE_H

#include <ctime>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include "crow_all.h"
#include "managers/HostelBackend.h"

namespace api {

struct ApiServerConfig {
    std::string bindAddress = "127.0.0.1";
    int port = 8080;
    std::string dataDir = "data";
    bool secureCookies = false; // Set true behind HTTPS termination
    std::vector<std::string> allowedOrigins = {
        "http://127.0.0.1:8080",
        "http://localhost:8080"
    };
};

/*
 * Enforces HTTP cookie session extraction, HttpOnly + SameSite=Lax (+ Secure when enabled),
 * server-bound CSRF token validation for state-changing cookie requests, and strict CORS allowlisting.
 */
class AuthMiddleware {
private:
    HostelBackend& backend;
    ApiServerConfig config;

    std::mutex csrfMutex;
    std::unordered_map<std::string, std::string> csrfBySession;

    static bool constantTimeEquals(const std::string& a, const std::string& b);

public:
    AuthMiddleware(HostelBackend& backend, const ApiServerConfig& config);

    bool isOriginAllowed(const std::string& origin) const;
    void applyCorsHeaders(const crow::request& req, crow::response& res) const;
    bool validateOriginForRequest(const crow::request& req, crow::response& outErrRes) const;

    std::string extractCookie(const crow::request& req, const std::string& cookieName) const;

    bool issueCsrfForSession(const std::string& sessionToken,
                             std::string& outCsrfToken,
                             std::string& outError,
                             std::time_t now = std::time(nullptr));
    void revokeSessionCsrf(const std::string& sessionToken);
    void pruneExpiredCsrfTokens(std::time_t now);
    std::size_t csrfTokenCountForTesting();

    void attachAuthCookies(crow::response& res,
                           const std::string& sessionToken,
                           const std::string& csrfToken,
                           long long maxAgeSeconds) const;
    void clearAuthCookies(crow::response& res) const;

    bool authenticate(const crow::request& req,
                      const std::string& requiredRole,
                      bool requireCsrf,
                      std::string& outSessionToken,
                      AuthSession& outSession,
                      crow::response& outErrRes,
                      std::time_t now = std::time(nullptr));
};

} // namespace api

#endif
