#include "api/AuthMiddleware.h"

#include <openssl/crypto.h>
#include "api/ApiHelpers.h"
#include "security/PasswordHasher.h"

namespace api {

AuthMiddleware::AuthMiddleware(HostelBackend& backendRef, const ApiServerConfig& cfg)
    : backend(backendRef), config(cfg) {}

bool AuthMiddleware::constantTimeEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size() || a.empty()) {
        return false;
    }
    return CRYPTO_memcmp(a.data(), b.data(), a.size()) == 0;
}

bool AuthMiddleware::isOriginAllowed(const std::string& origin) const {
    if (origin.empty()) {
        return true;
    }
    for (const std::string& allowed : config.allowedOrigins) {
        if (origin == allowed) {
            return true;
        }
    }
    return false;
}

void AuthMiddleware::applyCorsHeaders(const crow::request& req, crow::response& res) const {
    const std::string origin = req.get_header_value("Origin");
    if (!origin.empty() && isOriginAllowed(origin)) {
        res.set_header("Access-Control-Allow-Origin", origin);
        res.set_header("Access-Control-Allow-Credentials", "true");
        res.set_header("Access-Control-Allow-Headers", "Content-Type, X-CSRF-Token");
        res.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, PATCH, DELETE, OPTIONS");
        res.set_header("Vary", "Origin");
    }
}

bool AuthMiddleware::validateOriginForRequest(const crow::request& req, crow::response& outErrRes) const {
    const std::string origin = req.get_header_value("Origin");
    if (!origin.empty() && !isOriginAllowed(origin)) {
        outErrRes = makeErrorResponse(403, "ORIGIN_FORBIDDEN", "Cross-origin request from untrusted origin blocked.");
        return false;
    }
    return true;
}

std::string AuthMiddleware::extractCookie(const crow::request& req, const std::string& cookieName) const {
    const std::string cookieHeader = req.get_header_value("Cookie");
    if (cookieHeader.empty()) {
        return "";
    }
    std::size_t pos = 0;
    while (pos < cookieHeader.size()) {
        std::size_t semi = cookieHeader.find(';', pos);
        std::string pair = (semi == std::string::npos)
            ? cookieHeader.substr(pos)
            : cookieHeader.substr(pos, semi - pos);
        std::size_t eq = pair.find('=');
        if (eq != std::string::npos) {
            std::string name = trimCopy(pair.substr(0, eq));
            std::string val = trimCopy(pair.substr(eq + 1));
            if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
                val = val.substr(1, val.size() - 2);
            }
            if (name == cookieName) {
                return val;
            }
        }
        if (semi == std::string::npos) {
            break;
        }
        pos = semi + 1;
    }
    return "";
}

void AuthMiddleware::pruneExpiredCsrfTokens(std::time_t now) {
    // Copy candidate keys while holding csrfMutex, then validate outside the lock
    // to prevent any lock-order inversion with HostelBackend::stateMutex.
    std::vector<std::string> candidates;
    {
        std::lock_guard<std::mutex> lock(csrfMutex);
        if (csrfBySession.empty()) {
            return;
        }
        candidates.reserve(csrfBySession.size());
        for (const auto& entry : csrfBySession) {
            candidates.push_back(entry.first);
        }
    }

    std::vector<std::string> expired;
    for (const std::string& candidate : candidates) {
        AuthSession dummy;
        if (!backend.validateSession(candidate, dummy, now).ok) {
            expired.push_back(candidate);
        }
    }

    if (!expired.empty()) {
        std::lock_guard<std::mutex> lock(csrfMutex);
        for (const std::string& key : expired) {
            csrfBySession.erase(key);
        }
    }
}

std::size_t AuthMiddleware::csrfTokenCountForTesting() {
    std::lock_guard<std::mutex> lock(csrfMutex);
    return csrfBySession.size();
}

bool AuthMiddleware::issueCsrfForSession(const std::string& sessionToken,
                                         std::string& outCsrfToken,
                                         std::string& outError,
                                         std::time_t now) {
    if (sessionToken.empty()) {
        outError = "Cannot issue CSRF token without a valid session.";
        return false;
    }
    pruneExpiredCsrfTokens(now);
    std::string token;
    if (!PasswordHasher::generateSessionToken(token, outError)) {
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(csrfMutex);
        csrfBySession[sessionToken] = token;
    }
    outCsrfToken = token;
    return true;
}

void AuthMiddleware::revokeSessionCsrf(const std::string& sessionToken) {
    if (sessionToken.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(csrfMutex);
    csrfBySession.erase(sessionToken);
}

void AuthMiddleware::attachAuthCookies(crow::response& res,
                                       const std::string& sessionToken,
                                       const std::string& csrfToken,
                                       long long maxAgeSeconds) const {
    const std::string secureAttr = config.secureCookies ? "; Secure" : "";
    const std::string maxAgeStr = std::to_string(maxAgeSeconds);
    res.add_header("Set-Cookie",
                   "hostelos_session=" + sessionToken + "; Path=/; HttpOnly; SameSite=Lax; Max-Age=" +
                   maxAgeStr + secureAttr);
    res.add_header("Set-Cookie",
                   "hostelos_csrf=" + csrfToken + "; Path=/; SameSite=Lax; Max-Age=" +
                   maxAgeStr + secureAttr);
}

void AuthMiddleware::clearAuthCookies(crow::response& res) const {
    const std::string secureAttr = config.secureCookies ? "; Secure" : "";
    res.add_header("Set-Cookie",
                   "hostelos_session=; Path=/; HttpOnly; SameSite=Lax; Max-Age=0" + secureAttr);
    res.add_header("Set-Cookie",
                   "hostelos_csrf=; Path=/; SameSite=Lax; Max-Age=0" + secureAttr);
}

bool AuthMiddleware::authenticate(const crow::request& req,
                                  const std::string& requiredRole,
                                  bool requireCsrf,
                                  std::string& outSessionToken,
                                  AuthSession& outSession,
                                  crow::response& outErrRes,
                                  std::time_t now) {
    outSessionToken.clear();
    outSession = AuthSession{};

    if (!validateOriginForRequest(req, outErrRes)) {
        return false;
    }

    const std::string token = extractCookie(req, "hostelos_session");
    if (token.empty()) {
        outErrRes = makeErrorResponse(401, "UNAUTHORIZED", "Authentication required. Missing session cookie.");
        applyCorsHeaders(req, outErrRes);
        return false;
    }

    BackendStatus valStatus = backend.validateSession(token, outSession, now);
    if (!valStatus.ok) {
        revokeSessionCsrf(token);
        outErrRes = makeErrorResponse(401, "UNAUTHORIZED", valStatus.message);
        clearAuthCookies(outErrRes);
        applyCorsHeaders(req, outErrRes);
        return false;
    }

    if (!requiredRole.empty() && outSession.role != requiredRole) {
        outErrRes = makeErrorResponse(403, "FORBIDDEN", "Forbidden: requires " + requiredRole + " role.");
        applyCorsHeaders(req, outErrRes);
        return false;
    }

    if (requireCsrf) {
        const std::string headerCsrf = trimCopy(req.get_header_value("X-CSRF-Token"));
        const std::string cookieCsrf = extractCookie(req, "hostelos_csrf");
        std::string expectedCsrf;
        {
            std::lock_guard<std::mutex> lock(csrfMutex);
            auto it = csrfBySession.find(token);
            if (it != csrfBySession.end()) {
                expectedCsrf = it->second;
            }
        }
        if (headerCsrf.empty() ||
            expectedCsrf.empty() ||
            !constantTimeEquals(headerCsrf, expectedCsrf) ||
            (!cookieCsrf.empty() && !constantTimeEquals(headerCsrf, cookieCsrf))) {
            outErrRes = makeErrorResponse(403, "CSRF_VALIDATION_FAILED",
                                          "Missing or invalid CSRF token header (X-CSRF-Token).");
            applyCorsHeaders(req, outErrRes);
            return false;
        }
    }

    outSessionToken = token;
    return true;
}

} // namespace api
