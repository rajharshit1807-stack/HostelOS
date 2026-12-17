#ifndef API_SERVER_H
#define API_SERVER_H

#include <atomic>
#include <cstdint>
#include <ctime>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include "crow_all.h"
#include "api/AuthMiddleware.h"
#include "managers/HostelBackend.h"

namespace api {

// Lightweight global middleware ensuring security headers, CORS headers, and structured JSON on Crow 405s
struct ApiSecurityMiddleware {
    struct context {};

    AuthMiddleware* authMiddleware = nullptr;

    void before_handle(crow::request& req, crow::response& res, context& /*ctx*/) {
        if (authMiddleware != nullptr) {
            crow::response errRes;
            if (!authMiddleware->validateOriginForRequest(req, errRes)) {
                res = std::move(errRes);
                res.end();
                return;
            }
        }
    }

    void after_handle(crow::request& req, crow::response& res, context& /*ctx*/) {
        res.set_header("X-Content-Type-Options", "nosniff");
        res.set_header("X-Frame-Options", "DENY");
        res.set_header("Referrer-Policy", "same-origin");

        if (res.code == 405 && res.body.empty()) {
            crow::json::wvalue err;
            err["ok"] = false;
            err["code"] = "METHOD_NOT_ALLOWED";
            err["error"] = "HTTP method not allowed for this endpoint.";
            res.body = err.dump();
            res.set_header("Content-Type", "application/json; charset=utf-8");
        }
        if (authMiddleware != nullptr) {
            authMiddleware->applyCorsHeaders(req, res);
        }
    }
};

using HostelCrowApp = crow::App<ApiSecurityMiddleware>;

/*
 * Wraps HostelBackend + AuthMiddleware + Crow HTTP/JSON routes into a reusable server object
 * suitable for both standalone api_server execution and live HTTP automated integration tests.
 */
class HostelApiServer {
private:
    ApiServerConfig config;
    HostelBackend backend;
    AuthMiddleware auth;
    std::function<std::time_t()> clockFn;
    HostelCrowApp app;
    std::future<void> serverFuture;
    std::atomic<bool> routesConfigured;
    std::atomic<bool> running;

    std::time_t currentTime() const;

    void registerHealthRoutes();
    void registerAuthRoutes();
    void registerComplaintRoutes();
    void registerRoomRoutes();
    void registerMessRoutes();
    void registerLeaveRoutes();
    void registerCampusRoutes();
    void registerAnalyticsRoutes();
    void registerCatchallRoute();

public:
    explicit HostelApiServer(const ApiServerConfig& config = ApiServerConfig{},
                             std::function<std::time_t()> customClock = nullptr);
    ~HostelApiServer();

    bool initialize(std::string& errorMessage);
    void configureRoutes();

    // Blocking run for production / CLI server process
    void runBlocking();

    // Non-blocking start/stop for automated live HTTP integration tests
    bool startAsync(std::string& errorMessage);
    void stop();
    std::uint16_t boundPort() const;
    bool isRunning() const { return running.load(); }

    // Safe read-only startup helpers for CLI bootstrap & test setup
    bool requiresCliSetup() const;
    bool runCliInitialWardenSetup(const std::string& name,
                                  const std::string& password,
                                  std::string& outWardenId,
                                  std::string& errorMessage);
};

} // namespace api

#endif
