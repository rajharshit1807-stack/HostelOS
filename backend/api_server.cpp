#include <iostream>
#include <string>
#include "api/ApiServer.h"
#include "utils/ConsolePassword.h"

namespace {

bool readPositiveInt(const std::string& raw, int& outVal) {
    if (raw.empty()) return false;
    try {
        std::size_t idx = 0;
        int val = std::stoi(raw, &idx, 10);
        if (idx != raw.size() || val <= 0 || val > 65535) {
            return false;
        }
        outVal = val;
        return true;
    } catch (...) {
        return false;
    }
}

void printUsage() {
    std::cout << "Usage: hostelos_api [options]\n"
              << "Options:\n"
              << "  --data-dir <path>      Data directory (default: data)\n"
              << "  --port <1-65535>       Bind port (default: 8080)\n"
              << "  --host <ip>            Bind IP address (default: 127.0.0.1)\n"
              << "  --origin <url>         Add trusted CORS origin (default: localhost:8080 & 127.0.0.1:8080)\n"
              << "  --secure-cookies       Add Secure attribute to auth cookies (enable behind HTTPS)\n"
              << "  --setup-warden         Run interactive local first-time Warden bootstrap over CLI and exit\n"
              << "  --help                 Show this help message\n";
}

} // namespace

int main(int argc, char* argv[]) {
    api::ApiServerConfig cfg;
    bool runSetupOnly = false;
    bool customOriginSpecified = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--data-dir") {
            if (i + 1 >= argc) { printUsage(); return 1; }
            cfg.dataDir = argv[++i];
        } else if (arg == "--port") {
            if (i + 1 >= argc || !readPositiveInt(argv[i + 1], cfg.port)) {
                std::cerr << "Invalid --port value (expected 1-65535).\n";
                return 1;
            }
            ++i;
        } else if (arg == "--host") {
            if (i + 1 >= argc) { printUsage(); return 1; }
            cfg.bindAddress = argv[++i];
        } else if (arg == "--origin") {
            if (i + 1 >= argc) { printUsage(); return 1; }
            if (!customOriginSpecified) {
                cfg.allowedOrigins.clear();
                customOriginSpecified = true;
            }
            cfg.allowedOrigins.push_back(argv[++i]);
        } else if (arg == "--secure-cookies") {
            cfg.secureCookies = true;
        } else if (arg == "--setup-warden") {
            runSetupOnly = true;
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        } else {
            std::cerr << "Unknown argument: " << arg << "\n";
            printUsage();
            return 1;
        }
    }

    if (!customOriginSpecified) {
        cfg.allowedOrigins = {
            "http://127.0.0.1:" + std::to_string(cfg.port),
            "http://localhost:" + std::to_string(cfg.port)
        };
    }

    api::HostelApiServer server(cfg);
    std::string initErr;
    if (!server.initialize(initErr)) {
        std::cerr << "Startup error: " << initErr << "\n"
                  << "Existing CSV files were not modified. Fix or restore " << cfg.dataDir << "/ before retrying.\n";
        return 1;
    }

    if (runSetupOnly) {
        if (!server.requiresCliSetup()) {
            std::cout << "Installation already has an active Warden bootstrap (authBootstrapped=1).\n";
            return 0;
        }
        std::string name, password, wrdId, setupErr;
        std::cout << "=== HostelOS Trusted Local Initial Warden Setup ===\n"
                  << "Enter Initial Warden Name: ";
        if (!std::getline(std::cin, name)) return 1;
        std::cout << "Enter Initial Warden Password (min 8 chars): ";
        if (!ConsolePassword::readPassword(password)) return 1;
        if (!server.runCliInitialWardenSetup(name, password, wrdId, setupErr)) {
            std::cerr << "Setup failed: " << setupErr << "\n";
            return 1;
        }
        std::cout << "Initial Warden created via trusted local CLI! User ID: " << wrdId << "\n";
        return 0;
    }

    if (server.requiresCliSetup()) {
        std::cout << "[Notice] Initial Warden setup has not been completed yet.\n"
                  << "         Run `hostelos_api --data-dir " << cfg.dataDir
                  << " --setup-warden` (or `hostelos.exe --data-dir " << cfg.dataDir
                  << "`) locally before student registration/login.\n";
    }

    std::cout << "HostelOS Crow REST API listening on http://" << cfg.bindAddress << ":" << cfg.port
              << " (dataDir=" << cfg.dataDir << ")\n";
    server.runBlocking();
    return 0;
}
