#include <asio.hpp>
#include <atomic>
#include <cassert>
#include <cctype>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "api/ApiServer.h"
#include "storage/CsvUtils.h"

namespace fs = std::filesystem;

namespace {

struct HttpResponseData {
    int statusCode = 0;
    std::map<std::string, std::string> headers; // lowercased keys
    std::vector<std::string> setCookies;
    std::string body;

    std::string getHeader(const std::string& name) const {
        std::string key = name;
        for (char& ch : key) {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        auto it = headers.find(key);
        return (it != headers.end()) ? it->second : "";
    }
};

std::string toLowerCopy(const std::string& text) {
    std::string out = text;
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

std::string trimWs(const std::string& text) {
    std::size_t a = 0;
    while (a < text.size() && std::isspace(static_cast<unsigned char>(text[a]))) ++a;
    std::size_t b = text.size();
    while (b > a && std::isspace(static_cast<unsigned char>(text[b - 1]))) --b;
    return text.substr(a, b - a);
}

HttpResponseData sendHttpRequest(std::uint16_t port,
                                 const std::string& method,
                                 const std::string& target,
                                 const std::string& body = "",
                                 const std::string& sessionCookie = "",
                                 const std::string& csrfCookie = "",
                                 const std::string& csrfHeader = "",
                                 const std::string& originHeader = "") {
    asio::io_context io;
    asio::ip::tcp::socket sock(io);
    asio::ip::tcp::endpoint ep(asio::ip::make_address_v4("127.0.0.1"), port);
    sock.connect(ep);

    std::ostringstream req;
    req << method << " " << target << " HTTP/1.1\r\n"
        << "Host: 127.0.0.1:" << port << "\r\n"
        << "Connection: close\r\n";
    if (!originHeader.empty()) {
        req << "Origin: " << originHeader << "\r\n";
    }
    if (!sessionCookie.empty() || !csrfCookie.empty()) {
        req << "Cookie: ";
        bool first = true;
        if (!sessionCookie.empty()) {
            req << "hostelos_session=" << sessionCookie;
            first = false;
        }
        if (!csrfCookie.empty()) {
            if (!first) req << "; ";
            req << "hostelos_csrf=" << csrfCookie;
        }
        req << "\r\n";
    }
    if (!csrfHeader.empty()) {
        req << "X-CSRF-Token: " << csrfHeader << "\r\n";
    }
    if (!body.empty() || method == "POST" || method == "PUT" || method == "PATCH") {
        req << "Content-Type: application/json\r\n"
            << "Content-Length: " << body.size() << "\r\n";
    }
    req << "\r\n" << body;

    const std::string reqStr = req.str();
    asio::write(sock, asio::buffer(reqStr));

    std::string raw;
    std::array<char, 4096> buf{};
    asio::error_code ec;
    for (;;) {
        std::size_t n = sock.read_some(asio::buffer(buf), ec);
        if (n > 0) {
            raw.append(buf.data(), n);
        }
        if (ec == asio::error::eof) {
            break;
        }
        if (ec) {
            break;
        }
    }

    HttpResponseData res;
    std::size_t hdrEnd = raw.find("\r\n\r\n");
    std::size_t sepLen = 4;
    if (hdrEnd == std::string::npos) {
        hdrEnd = raw.find("\n\n");
        sepLen = 2;
    }
    assert(hdrEnd != std::string::npos);

    std::string hdrBlock = raw.substr(0, hdrEnd);
    res.body = raw.substr(hdrEnd + sepLen);

    std::istringstream iss(hdrBlock);
    std::string statusLine;
    std::getline(iss, statusLine);
    if (!statusLine.empty() && statusLine.back() == '\r') statusLine.pop_back();
    std::istringstream statusStream(statusLine);
    std::string httpVer;
    statusStream >> httpVer >> res.statusCode;

    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = toLowerCopy(trimWs(line.substr(0, colon)));
        std::string val = trimWs(line.substr(colon + 1));
        if (key == "set-cookie") {
            res.setCookies.push_back(val);
        } else {
            res.headers[key] = val;
        }
    }
    return res;
}

std::string extractCookieValue(const std::vector<std::string>& setCookies, const std::string& name) {
    const std::string prefix = name + "=";
    for (const std::string& hdr : setCookies) {
        if (hdr.rfind(prefix, 0) == 0) {
            std::size_t semi = hdr.find(';', prefix.size());
            return (semi == std::string::npos)
                ? hdr.substr(prefix.size())
                : hdr.substr(prefix.size(), semi - prefix.size());
        }
    }
    return "";
}

std::string findSetCookieLine(const std::vector<std::string>& setCookies, const std::string& name) {
    const std::string prefix = name + "=";
    for (const std::string& hdr : setCookies) {
        if (hdr.rfind(prefix, 0) == 0) {
            return hdr;
        }
    }
    return "";
}

crow::json::rvalue parseJsonAssert(const std::string& text) {
    crow::json::rvalue val = crow::json::load(text);
    assert(val);
    return val;
}

} // namespace

int main() {
    const std::string testDir = "backend/tests/tmp_api_server_test";
    assert(testDir != "data" && testDir.find("tmp_") != std::string::npos);
    std::error_code ec;
    fs::remove_all(testDir, ec);

    std::time_t t0 = 0;
    assert(CsvUtils::parseIsoUtc("2026-12-17T01:00:00Z", t0)); // 06:30 IST
    std::atomic<std::time_t> mockClock(t0);

    const std::uint16_t port1 = 18081;
    std::string wrdId = "WRD-101";

    {
        api::ApiServerConfig cfg;
        cfg.bindAddress = "127.0.0.1";
        cfg.port = port1;
        cfg.dataDir = testDir;
        cfg.allowedOrigins = {
            "http://127.0.0.1:" + std::to_string(port1),
            "http://localhost:" + std::to_string(port1)
        };

        api::HostelApiServer server(cfg, [&]() { return mockClock.load(); });
        std::string err;
        assert(server.initialize(err));
        assert(server.startAsync(err));

        // 1. Health & no HTTP admin bootstrap
        {
            HttpResponseData h = sendHttpRequest(port1, "GET", "/api/health");
            assert(h.statusCode == 200);
            auto j = parseJsonAssert(h.body);
            assert(j["ok"].b() && std::string(j["status"].s()) == "healthy");
            assert(!j["bootstrapped"].b() && j["requiresCliSetup"].b());

            // Unrestricted HTTP Warden bootstrap MUST NOT exist
            HttpResponseData noAdmin = sendHttpRequest(port1, "POST", "/api/auth/setup-warden",
                                                       "{\"name\":\"Evil\",\"password\":\"Pass#1234\"}");
            assert(noAdmin.statusCode == 404);

            // Student registration BEFORE CLI Warden setup rejected (403)
            HttpResponseData earlyReg = sendHttpRequest(
                port1, "POST", "/api/auth/register",
                "{\"name\":\"Early\",\"rollNumber\":\"2025E1\",\"password\":\"StudentPass#1\"}");
            assert(earlyReg.statusCode == 403);
        }

        // Complete initial Warden setup via trusted CLI method
        assert(server.runCliInitialWardenSetup("Dr. API Warden", "WardenApi#1", wrdId, err));
        assert(wrdId == "WRD-101");
        {
            HttpResponseData h = sendHttpRequest(port1, "GET", "/api/health");
            assert(h.statusCode == 200);
            auto j = parseJsonAssert(h.body);
            assert(j["bootstrapped"].b() && !j["requiresCliSetup"].b());
        }

        // 2. Register 4 students via HTTP API
        auto registerStudent = [&](const std::string& name, const std::string& roll, const std::string& pass) {
            crow::json::wvalue req;
            req["name"] = name;
            req["rollNumber"] = roll;
            req["password"] = pass;
            HttpResponseData r = sendHttpRequest(port1, "POST", "/api/auth/register", req.dump());
            assert(r.statusCode == 201);
            auto j = parseJsonAssert(r.body);
            assert(j["ok"].b() && std::string(j["approvalStatus"].s()) == "Pending");
            return std::string(j["studentId"].s());
        };
        const std::string s1 = registerStudent("Aarav Mehta", "2025CS101", "PassStudent#1");
        const std::string s2 = registerStudent("Diya Kapoor", "2025CS102", "PassStudent#2");
        const std::string s3 = registerStudent("Kabir Sen", "2025CS103", "PassStudent#3");
        const std::string s4 = registerStudent("Maya Nair", "2025CS104", "PassStudent#4");

        // Pending student cannot login
        assert(sendHttpRequest(port1, "POST", "/api/auth/login",
                               "{\"identifier\":\"2025CS101\",\"password\":\"PassStudent#1\"}").statusCode == 403);

        // 3. Invalid creds, CORS, cookie attributes, CSRF protection, logout & expiry
        std::string wrdCookie, wrdCsrf;
        {
            // Bad password -> 401
            assert(sendHttpRequest(port1, "POST", "/api/auth/login",
                                   "{\"identifier\":\"WRD-101\",\"password\":\"WrongPass!\"}").statusCode == 401);

            // Disallowed CORS origin rejected cleanly
            assert(sendHttpRequest(port1, "GET", "/api/health", "", "", "", "", "https://evil.example").statusCode == 403);

            // Valid login -> HttpOnly + SameSite=Lax cookie, CSRF token, NO hash/session token in body
            HttpResponseData loginRes = sendHttpRequest(
                port1, "POST", "/api/auth/login",
                "{\"identifier\":\"WRD-101\",\"password\":\"WardenApi#1\"}",
                "", "", "", "http://127.0.0.1:18081");
            assert(loginRes.statusCode == 200);
            assert(loginRes.getHeader("access-control-allow-origin") == "http://127.0.0.1:18081");
            assert(loginRes.body.find("passwordHash") == std::string::npos);
            assert(loginRes.body.find("$argon2id$") == std::string::npos);

            const std::string sessLine = findSetCookieLine(loginRes.setCookies, "hostelos_session");
            assert(sessLine.find("HttpOnly") != std::string::npos);
            assert(sessLine.find("SameSite=Lax") != std::string::npos);
            wrdCookie = extractCookieValue(loginRes.setCookies, "hostelos_session");
            wrdCsrf = extractCookieValue(loginRes.setCookies, "hostelos_csrf");
            assert(!wrdCookie.empty() && !wrdCsrf.empty());
            assert(loginRes.body.find(wrdCookie) == std::string::npos); // HttpOnly session NEVER leaked in JSON!

            // Unauthenticated /me -> 401
            assert(sendHttpRequest(port1, "GET", "/api/me").statusCode == 401);

            // State-changing without CSRF -> 403; wrong CSRF -> 403
            assert(sendHttpRequest(port1, "POST", "/api/blocks", "{\"name\":\"Block A\"}", wrdCookie).statusCode == 403);
            assert(sendHttpRequest(port1, "POST", "/api/blocks", "{\"name\":\"Block A\"}",
                                   wrdCookie, wrdCsrf, "bad_csrf_token").statusCode == 403);

            // Valid logout invalidates cookie immediately
            HttpResponseData outRes = sendHttpRequest(port1, "POST", "/api/auth/logout", "{}", wrdCookie, wrdCsrf, wrdCsrf);
            assert(outRes.statusCode == 200);
            assert(sendHttpRequest(port1, "GET", "/api/me", "", wrdCookie).statusCode == 401);

            // Login again & verify session expiry via injectable clock
            HttpResponseData reLogin = sendHttpRequest(
                port1, "POST", "/api/auth/login",
                "{\"identifier\":\"WRD-101\",\"password\":\"WardenApi#1\"}");
            assert(reLogin.statusCode == 200);
            std::string expCookie = extractCookieValue(reLogin.setCookies, "hostelos_session");
            mockClock.store(t0 + 90000); // > 86400s TTL
            assert(sendHttpRequest(port1, "GET", "/api/me", "", expCookie).statusCode == 401);
            mockClock.store(t0 + 10);

            // Fresh Warden login for workflow tests
            HttpResponseData fresh = sendHttpRequest(
                port1, "POST", "/api/auth/login",
                "{\"identifier\":\"WRD-101\",\"password\":\"WardenApi#1\"}");
            assert(fresh.statusCode == 200);
            wrdCookie = extractCookieValue(fresh.setCookies, "hostelos_session");
            wrdCsrf = extractCookieValue(fresh.setCookies, "hostelos_csrf");
        }

        // 4. Malformed JSON, >64KiB body, 404, 405
        {
            assert(sendHttpRequest(port1, "POST", "/api/blocks", "{invalid", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 400);
            assert(sendHttpRequest(port1, "POST", "/api/blocks", "[1,2,3]", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 400);
            std::string huge(70000, 'a');
            assert(sendHttpRequest(port1, "POST", "/api/blocks", huge, wrdCookie, wrdCsrf, wrdCsrf).statusCode == 413);
            assert(sendHttpRequest(port1, "GET", "/api/no-such-route").statusCode == 404);
            HttpResponseData m405 = sendHttpRequest(port1, "POST", "/api/health", "{}");
            assert(m405.statusCode == 405 && m405.body.find("METHOD_NOT_ALLOWED") != std::string::npos);
        }

        // 5. Room Setup (Blocks, Rooms, Paired Approval + Concurrent Last-Bed Race)
        std::string blkId, rm1, rm2, rmSingle;
        {
            auto rBlk = sendHttpRequest(port1, "POST", "/api/blocks", "{\"name\":\"Block A\"}",
                                        wrdCookie, wrdCsrf, wrdCsrf);
            assert(rBlk.statusCode == 201);
            blkId = std::string(parseJsonAssert(rBlk.body)["blockId"].s());

            auto mkRoom = [&](const std::string& num, int cap) {
                crow::json::wvalue j;
                j["blockId"] = blkId;
                j["roomNumber"] = num;
                j["capacity"] = cap;
                auto rr = sendHttpRequest(port1, "POST", "/api/rooms", j.dump(), wrdCookie, wrdCsrf, wrdCsrf);
                assert(rr.statusCode == 201);
                return std::string(parseJsonAssert(rr.body)["roomId"].s());
            };
            rm1 = mkRoom("101", 2);
            rm2 = mkRoom("102", 2);
            rmSingle = mkRoom("103", 1); // Only 1 bed -> concurrency test target!
            // Capacity 1..6 valid; 0, negative, >6, and fractional values rejected (HTTP 400)
            std::string rmSix = mkRoom("104", 6);
            assert(sendHttpRequest(port1, "POST", "/api/rooms",
                                   "{\"blockId\":\"" + blkId + "\",\"roomNumber\":\"105\",\"capacity\":0}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 400);
            assert(sendHttpRequest(port1, "POST", "/api/rooms",
                                   "{\"blockId\":\"" + blkId + "\",\"roomNumber\":\"105\",\"capacity\":-1}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 400);
            assert(sendHttpRequest(port1, "POST", "/api/rooms",
                                   "{\"blockId\":\"" + blkId + "\",\"roomNumber\":\"105\",\"capacity\":7}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 400);
            assert(sendHttpRequest(port1, "POST", "/api/rooms",
                                   "{\"blockId\":\"" + blkId + "\",\"roomNumber\":\"105\",\"capacity\":2.5}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 400);
            assert(sendHttpRequest(port1, "PATCH", "/api/rooms/" + rmSix,
                                   "{\"capacity\":7}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 400);
            assert(sendHttpRequest(port1, "PATCH", "/api/rooms/" + rmSix,
                                   "{\"capacity\":2.5}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 400);
            assert(sendHttpRequest(port1, "PATCH", "/api/rooms/" + rmSix,
                                   "{\"capacity\":4}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);

            // Approve s1 paired with rm1
            assert(sendHttpRequest(port1, "PATCH", "/api/students/" + s1 + "/approval",
                                   "{\"approve\":true,\"allocateRoomId\":\"" + rm1 + "\"}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
            // Approve s2, s3, s4 without room
            for (const std::string& sid : {s2, s3, s4}) {
                assert(sendHttpRequest(port1, "PATCH", "/api/students/" + sid + "/approval",
                                       "{\"approve\":true}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
            }

            // Concurrent allocation race for final bed in rmSingle: 1 succeeds (201), 1 fails (409)
            std::atomic<int> codeA(0), codeB(0);
            std::thread tA([&]() {
                auto r = sendHttpRequest(port1, "POST", "/api/allocations",
                                         "{\"studentId\":\"" + s3 + "\",\"roomId\":\"" + rmSingle + "\"}",
                                         wrdCookie, wrdCsrf, wrdCsrf);
                codeA.store(r.statusCode);
            });
            std::thread tB([&]() {
                auto r = sendHttpRequest(port1, "POST", "/api/allocations",
                                         "{\"studentId\":\"" + s4 + "\",\"roomId\":\"" + rmSingle + "\"}",
                                         wrdCookie, wrdCsrf, wrdCsrf);
                codeB.store(r.statusCode);
            });
            tA.join();
            tB.join();
            assert((codeA == 201 && codeB == 409) || (codeA == 409 && codeB == 201));
        }

        // Student logins (s1 allocated in rm1, s2 unallocated)
        std::string s1Cookie, s1Csrf, s2Cookie, s2Csrf;
        {
            auto l1 = sendHttpRequest(port1, "POST", "/api/auth/login",
                                      "{\"identifier\":\"2025CS101\",\"password\":\"PassStudent#1\"}");
            assert(l1.statusCode == 200);
            s1Cookie = extractCookieValue(l1.setCookies, "hostelos_session");
            s1Csrf = extractCookieValue(l1.setCookies, "hostelos_csrf");

            auto l2 = sendHttpRequest(port1, "POST", "/api/auth/login",
                                      "{\"identifier\":\"2025CS102\",\"password\":\"PassStudent#2\"}");
            assert(l2.statusCode == 200);
            s2Cookie = extractCookieValue(l2.setCookies, "hostelos_session");
            s2Csrf = extractCookieValue(l2.setCookies, "hostelos_csrf");
        }

        // 6. Role boundaries, student room privacy & hash exclusion
        {
            assert(sendHttpRequest(port1, "GET", "/api/users", "", s1Cookie).statusCode == 403);
            assert(sendHttpRequest(port1, "GET", "/api/students", "", s1Cookie).statusCode == 403);
            assert(sendHttpRequest(port1, "GET", "/api/blocks", "", s1Cookie).statusCode == 403);
            // Unauthenticated campus read endpoints must return 401
            assert(sendHttpRequest(port1, "GET", "/api/campus").statusCode == 401);
            assert(sendHttpRequest(port1, "GET", "/api/routes?from=NOD-101&to=NOD-102").statusCode == 401);
            // Authenticated Student has read-only access to /api/campus, but zero write access
            assert(sendHttpRequest(port1, "GET", "/api/campus", "", s1Cookie).statusCode == 200);
            assert(sendHttpRequest(port1, "POST", "/api/campus/nodes",
                                   "{\"name\":\"Blocked\",\"type\":\"Other\"}",
                                   s1Cookie, s1Csrf, s1Csrf).statusCode == 403);
            assert(sendHttpRequest(port1, "PATCH", "/api/campus/nodes/NODE-101",
                                   "{\"name\":\"Blocked\",\"type\":\"Other\"}",
                                   s1Cookie, s1Csrf, s1Csrf).statusCode == 403);
            assert(sendHttpRequest(port1, "DELETE", "/api/campus/nodes/NODE-101",
                                   "", s1Cookie, s1Csrf, s1Csrf).statusCode == 403);
            assert(sendHttpRequest(port1, "POST", "/api/campus/edges",
                                   "{\"fromNodeId\":\"NODE-101\",\"toNodeId\":\"NODE-102\",\"distanceMetres\":100}",
                                   s1Cookie, s1Csrf, s1Csrf).statusCode == 403);
            assert(sendHttpRequest(port1, "PATCH", "/api/campus/edges",
                                   "{\"fromNodeId\":\"NODE-101\",\"toNodeId\":\"NODE-102\",\"distanceMetres\":100}",
                                   s1Cookie, s1Csrf, s1Csrf).statusCode == 403);
            assert(sendHttpRequest(port1, "DELETE", "/api/campus/edges?from=NODE-101&to=NODE-102",
                                   "", s1Cookie, s1Csrf, s1Csrf).statusCode == 403);
            assert(sendHttpRequest(port1, "GET", "/api/reports/overview", "", s1Cookie).statusCode == 403);
            assert(sendHttpRequest(port1, "GET", "/api/reports/export/overview", "", s1Cookie).statusCode == 403);

            // Student room listing hides occupantIds completely
            HttpResponseData pubRooms = sendHttpRequest(port1, "GET", "/api/rooms", "", s1Cookie);
            assert(pubRooms.statusCode == 200);
            assert(pubRooms.body.find("occupantIds") == std::string::npos);

            // Warden /api/users hides passwordHash completely
            HttpResponseData wUsers = sendHttpRequest(port1, "GET", "/api/users", "", wrdCookie);
            assert(wUsers.statusCode == 200);
            assert(wUsers.body.find("passwordHash") == std::string::npos);
            assert(wUsers.body.find("$argon2id$") == std::string::npos);

            // Profile edit & password change via /api/me
            assert(sendHttpRequest(port1, "PATCH", "/api/me", "{\"name\":\"Aarav R. Mehta\"}",
                                   s1Cookie, s1Csrf, s1Csrf).statusCode == 200);
        }

        // 7. Complaints, Cross-Student Privacy, Status/Undo & Transfers
        std::string cmp1;
        {
            // Unallocated student s2 cannot file room complaint
            assert(sendHttpRequest(port1, "POST", "/api/complaints",
                                   "{\"category\":\"Electrical\",\"issue\":\"Faulty tubelight\",\"description\":\"Dark\"}",
                                   s2Cookie, s2Csrf, s2Csrf).statusCode == 403);

            // Removed 'Hazardous waste' predefined issue rejected directly with HTTP 400
            assert(sendHttpRequest(port1, "POST", "/api/complaints",
                                   "{\"category\":\"Cleaning\",\"issue\":\"Hazardous waste\",\"description\":\"Broken glass\"}",
                                   s1Cookie, s1Csrf, s1Csrf).statusCode == 400);

            // Direct attempts to inject manual safetyHazard or priority by Student rejected with HTTP 400
            assert(sendHttpRequest(port1, "POST", "/api/complaints",
                                   "{\"category\":\"Cleaning\",\"issue\":\"Routine room cleaning\",\"description\":\"Sweep\",\"safetyHazard\":true}",
                                   s1Cookie, s1Csrf, s1Csrf).statusCode == 400);
            assert(sendHttpRequest(port1, "POST", "/api/complaints",
                                   "{\"category\":\"Electrical\",\"issue\":\"Faulty tubelight\",\"description\":\"Flickers\",\"priority\":\"P1\"}",
                                   s1Cookie, s1Csrf, s1Csrf).statusCode == 400);

            // s1 files Short circuit WITHOUT manual safetyHazard -> automatically P1 + safetyHazard=true + Student instructions
            HttpResponseData cRes = sendHttpRequest(
                port1, "POST", "/api/complaints",
                "{\"category\":\"Electrical\",\"issue\":\"Short circuit\",\"description\":\"Sparks\"}",
                s1Cookie, s1Csrf, s1Csrf);
            assert(cRes.statusCode == 201);
            auto cj = parseJsonAssert(cRes.body);
            cmp1 = std::string(cj["complaintId"].s());
            assert(std::string(cj["complaint"]["priority"].s()) == "P1");
            assert(cj["complaint"]["safetyHazard"].b());
            assert(std::string(cj["complaint"]["safetyInstructions"].s()).find("contact your hostel warden") != std::string::npos);

            // Allocate s2 to rm2 -> s2 still CANNOT view s1's complaint!
            assert(sendHttpRequest(port1, "POST", "/api/allocations",
                                   "{\"studentId\":\"" + s2 + "\",\"roomId\":\"" + rm2 + "\"}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 201);
            assert(sendHttpRequest(port1, "GET", "/api/complaints/" + cmp1, "", s2Cookie).statusCode == 403);

            // Custom complaint submitted -> provisional P3 + needsWardenReview; Warden upgrades to P1 emergency -> safetyInstructions preserved
            HttpResponseData customRes = sendHttpRequest(
                port1, "POST", "/api/complaints",
                "{\"category\":\"Furniture\",\"issue\":\"Other furniture issue\",\"description\":\"Metal bunk bed sparking near switchboard\"}",
                s2Cookie, s2Csrf, s2Csrf);
            assert(customRes.statusCode == 201);
            auto custJ = parseJsonAssert(customRes.body);
            std::string cmpCust = std::string(custJ["complaintId"].s());
            assert(std::string(custJ["complaint"]["priority"].s()) == "P3");
            assert(custJ["complaint"]["needsWardenReview"].b());
            assert(!custJ["complaint"]["safetyHazard"].b());
            assert(sendHttpRequest(port1, "PATCH", "/api/complaints/" + cmpCust + "/priority",
                                   "{\"priority\":\"P1\",\"reason\":\"Warden confirmed electrical hazard near bed\"}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
            HttpResponseData s2CustAfter = sendHttpRequest(port1, "GET", "/api/complaints/" + cmpCust, "", s2Cookie);
            assert(s2CustAfter.statusCode == 200);
            auto s2CustJ = parseJsonAssert(s2CustAfter.body);
            assert(std::string(s2CustJ["complaint"]["priority"].s()) == "P1");
            assert(std::string(s2CustJ["complaint"]["safetyInstructions"].s()).find("contact your hostel warden") != std::string::npos);

            // Resolve cmpCust cleanly so final complaint count matches
            assert(sendHttpRequest(port1, "PATCH", "/api/complaints/" + cmpCust + "/status",
                                   "{\"status\":\"In Progress\"}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
            assert(sendHttpRequest(port1, "PATCH", "/api/complaints/" + cmpCust + "/status",
                                   "{\"status\":\"Resolved\",\"resolutionNotes\":\"Insulated switchboard away from bunk\"}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);

            // Warden prioritizes and views complaint -> receives Warden-targeted safety instructions
            HttpResponseData wPrio = sendHttpRequest(port1, "GET", "/api/complaints/prioritized", "", wrdCookie);
            assert(wPrio.statusCode == 200);
            assert(wPrio.body.find("Arrange urgent assistance from the appropriate maintenance or campus emergency team") != std::string::npos);
            assert(wPrio.body.find("contact your hostel warden") == std::string::npos);
            assert(sendHttpRequest(port1, "PATCH", "/api/complaints/" + cmp1 + "/status",
                                   "{\"status\":\"In Progress\"}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
            assert(sendHttpRequest(port1, "POST", "/api/complaints/undo",
                                   "{\"reason\":\"Wrong ticket selected\"}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
            mockClock.store(t0 + 100);
            assert(sendHttpRequest(port1, "PATCH", "/api/complaints/" + cmp1 + "/status",
                                   "{\"status\":\"In Progress\"}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
            mockClock.store(t0 + 400);
            assert(sendHttpRequest(port1, "PATCH", "/api/complaints/" + cmp1 + "/status",
                                   "{\"status\":\"Resolved\",\"resolutionNotes\":\"Fixed breaker\"}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);

            // Student transfer workflow
            auto trReq = sendHttpRequest(port1, "POST", "/api/transfers",
                                         "{\"toRoomId\":\"" + rm2 + "\",\"reason\":\"Study group\"}",
                                         s1Cookie, s1Csrf, s1Csrf);
            assert(trReq.statusCode == 201);
            std::string trId = std::string(parseJsonAssert(trReq.body)["transferId"].s());
            assert(sendHttpRequest(port1, "PATCH", "/api/transfers/" + trId + "/decision",
                                   "{\"approve\":true,\"note\":\"Approved\"}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
        }

        // 8. Mess & Leave Workflows (including cutoff enforcement)
        {
            assert(sendHttpRequest(port1, "GET", "/api/mess/menu", "", s1Cookie).statusCode == 200);
            // 2026-12-19 Breakfast cutoff is 2026-12-18 22:00 IST, so at t0 (2026-12-17 06:30 IST) opt-out succeeds
            assert(sendHttpRequest(port1, "PUT", "/api/mess/preferences",
                                   "{\"mealDate\":\"2026-12-19\",\"meal\":\"Breakfast\",\"attending\":false}",
                                   s1Cookie, s1Csrf, s1Csrf).statusCode == 200);
            assert(sendHttpRequest(port1, "GET", "/api/mess/demand?date=2026-12-19&meal=Breakfast",
                                   "", wrdCookie).statusCode == 200);

            // Leave submission, edit, approval, cancel test
            std::time_t dep = 0, ret = 0;
            assert(CsvUtils::parseIsoUtc("2026-12-20T00:00:00Z", dep));
            assert(CsvUtils::parseIsoUtc("2026-12-20T12:00:00Z", ret));
            auto lvRes = sendHttpRequest(port1, "POST", "/api/leaves",
                                         "{\"departureAt\":" + std::to_string(dep) +
                                         ",\"returnAt\":" + std::to_string(ret) + ",\"reason\":\"Family visit\"}",
                                         s2Cookie, s2Csrf, s2Csrf);
            assert(lvRes.statusCode == 201);
            std::string lvId = std::string(parseJsonAssert(lvRes.body)["leaveId"].s());
            assert(sendHttpRequest(port1, "PATCH", "/api/leaves/" + lvId,
                                   "{\"departureAt\":" + std::to_string(dep) +
                                   ",\"returnAt\":" + std::to_string(ret) + ",\"reason\":\"Updated reason\"}",
                                   s2Cookie, s2Csrf, s2Csrf).statusCode == 200);
            assert(sendHttpRequest(port1, "PATCH", "/api/leaves/" + lvId + "/decision",
                                   "{\"approve\":true,\"note\":\"Safe travels\"}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
            // Student cannot cancel an already Approved leave
            assert(sendHttpRequest(port1, "DELETE", "/api/leaves/" + lvId, "", s2Cookie, s2Csrf, s2Csrf).statusCode == 400);
        }

        // 9. Campus Route Optimization & Analytics + CSV Exports
        {
            auto n1 = sendHttpRequest(port1, "POST", "/api/campus/nodes",
                                      "{\"name\":\"Maintenance Office\",\"type\":\"Maintenance\"}",
                                      wrdCookie, wrdCsrf, wrdCsrf);
            auto n2 = sendHttpRequest(port1, "POST", "/api/campus/nodes",
                                      "{\"name\":\"Hostel Block A\",\"type\":\"Hostel\"}",
                                      wrdCookie, wrdCsrf, wrdCsrf);
            assert(n1.statusCode == 201 && n2.statusCode == 201);
            std::string id1 = std::string(parseJsonAssert(n1.body)["nodeId"].s());
            std::string id2 = std::string(parseJsonAssert(n2.body)["nodeId"].s());

            assert(sendHttpRequest(port1, "POST", "/api/campus/edges",
                                   "{\"fromNodeId\":\"" + id1 + "\",\"toNodeId\":\"" + id2 + "\",\"distanceMetres\":320}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 201);
            assert(sendHttpRequest(port1, "PATCH", "/api/blocks/" + blkId + "/node",
                                   "{\"nodeId\":\"" + id2 + "\"}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);

            auto routeRes = sendHttpRequest(port1, "GET",
                                            "/api/routes/complaint/" + cmp1 + "?from=" + id1, "", wrdCookie);
            assert(routeRes.statusCode == 200);
            auto rj = parseJsonAssert(routeRes.body);
            assert(rj["route"]["reachable"].b() && rj["route"]["totalDistanceMetres"].i() == 320);

            // Student can calculate shortest route between two campus locations (read-only),
            // but complaint-specific routing remains strictly Warden-only (403)
            auto stuRouteRes = sendHttpRequest(port1, "GET",
                                               "/api/routes?from=" + id1 + "&to=" + id2, "", s1Cookie);
            assert(stuRouteRes.statusCode == 200);
            auto srj = parseJsonAssert(stuRouteRes.body);
            assert(srj["route"]["reachable"].b() && srj["route"]["totalDistanceMetres"].i() == 320);
            assert(sendHttpRequest(port1, "GET",
                                   "/api/routes/complaint/" + cmp1 + "?from=" + id1, "", s1Cookie).statusCode == 403);

            // Both allocated students (in blkId linked to id2) receive blockNodeId == id2; unlinking clears it
            auto myRoom1 = sendHttpRequest(port1, "GET", "/api/rooms/my", "", s1Cookie);
            assert(myRoom1.statusCode == 200);
            assert(std::string(parseJsonAssert(myRoom1.body)["blockNodeId"].s()) == id2);
            auto myRoom2 = sendHttpRequest(port1, "GET", "/api/rooms/my", "", s2Cookie);
            assert(myRoom2.statusCode == 200);
            assert(std::string(parseJsonAssert(myRoom2.body)["blockNodeId"].s()) == id2);
            assert(sendHttpRequest(port1, "PATCH", "/api/blocks/" + blkId + "/node",
                                   "{\"nodeId\":\"\"}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
            auto myRoomUnlinked = sendHttpRequest(port1, "GET", "/api/rooms/my", "", s1Cookie);
            assert(myRoomUnlinked.statusCode == 200);
            assert(std::string(parseJsonAssert(myRoomUnlinked.body)["blockNodeId"].s()).empty());
            assert(sendHttpRequest(port1, "PATCH", "/api/blocks/" + blkId + "/node",
                                   "{\"nodeId\":\"" + id2 + "\"}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);

            auto ovRes = sendHttpRequest(port1, "GET", "/api/reports/overview", "", wrdCookie);
            assert(ovRes.statusCode == 200);
            auto ovj = parseJsonAssert(ovRes.body);
            assert(ovj["overview"]["totalComplaints"].i() == 2);

            auto expRes = sendHttpRequest(port1, "GET", "/api/reports/export/overview", "", wrdCookie);
            assert(expRes.statusCode == 200);
            assert(expRes.getHeader("content-type").find("text/csv") != std::string::npos);
            assert(expRes.body.find("metric,value,notes") != std::string::npos);

            // 1) PATCH /api/rooms/:id requires exactly one editable field (prevents partial updates)
            assert(sendHttpRequest(port1, "PATCH", "/api/rooms/" + rm2, "{}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 400);
            assert(sendHttpRequest(port1, "PATCH", "/api/rooms/" + rm2,
                                   "{\"capacity\":4,\"roomNumber\":\"102X\"}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 400);
            assert(sendHttpRequest(port1, "PATCH", "/api/rooms/" + rm2, "{\"capacity\":3}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);

            assert(sendHttpRequest(port1, "PUT", "/api/mess/menu",
                                   "{\"weekday\":\"Saturday\",\"meal\":\"Lunch\",\"menuText\":\"Rajma Chawal\",\"enabled\":true}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
            assert(sendHttpRequest(port1, "PUT", "/api/mess/deadlines",
                                   "{\"meal\":\"Lunch\",\"cutoffTime\":\"08:30\",\"dayOffset\":0,\"serviceTime\":\"12:30\"}",
                                   wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
            assert(sendHttpRequest(port1, "GET", "/api/mess/counts?format=csv", "", wrdCookie).statusCode == 200);
            assert(sendHttpRequest(port1, "GET", "/api/reports/complaints", "", wrdCookie).statusCode == 200);
            assert(sendHttpRequest(port1, "GET", "/api/reports/rooms", "", wrdCookie).statusCode == 200);

            // 2) Mess analytics & export date-range validation (required + max 366 inclusive days)
            assert(sendHttpRequest(port1, "GET", "/api/reports/mess", "", wrdCookie).statusCode == 400);
            assert(sendHttpRequest(port1, "GET", "/api/reports/export/mess", "", wrdCookie).statusCode == 400);
            assert(sendHttpRequest(port1, "GET", "/api/reports/mess?fromDate=2024-01-01&toDate=2025-01-01", "", wrdCookie).statusCode == 400);
            assert(sendHttpRequest(port1, "GET", "/api/reports/export/mess?fromDate=2024-01-01&toDate=2025-01-01", "", wrdCookie).statusCode == 400);
            assert(sendHttpRequest(port1, "GET", "/api/reports/mess?fromDate=2024-01-01&toDate=2024-12-31", "", wrdCookie).statusCode == 200);
            assert(sendHttpRequest(port1, "GET", "/api/reports/mess?fromDate=2026-12-19&toDate=2026-12-19", "", wrdCookie).statusCode == 200);
            assert(sendHttpRequest(port1, "GET", "/api/reports/leaves", "", wrdCookie).statusCode == 200);
            assert(sendHttpRequest(port1, "GET", "/api/reports/export/mess?fromDate=2026-12-19&toDate=2026-12-19", "", wrdCookie).statusCode == 200);
            assert(sendHttpRequest(port1, "GET", "/api/allocations/history", "", wrdCookie).statusCode == 200);

            // Regression M-1: Shared validation on complaint & leave CSV export endpoints
            assert(sendHttpRequest(port1, "GET", "/api/reports/export/complaints?fromAt=2000000000&toAt=1000000000", "", wrdCookie).statusCode == 400);
            assert(sendHttpRequest(port1, "GET", "/api/reports/export/complaints?category=InvalidCat", "", wrdCookie).statusCode == 400);
            assert(sendHttpRequest(port1, "GET", "/api/reports/export/complaints?priority=P9", "", wrdCookie).statusCode == 400);
            assert(sendHttpRequest(port1, "GET", "/api/reports/export/complaints?fromAt=notadate", "", wrdCookie).statusCode == 400);
            assert(sendHttpRequest(port1, "GET", "/api/reports/export/complaints?category=Electrical", "", wrdCookie).statusCode == 200);
            assert(sendHttpRequest(port1, "GET", "/api/reports/export/leaves?fromAt=2000000000&toAt=1000000000", "", wrdCookie).statusCode == 400);
            assert(sendHttpRequest(port1, "GET", "/api/reports/export/leaves?fromAt=invalid", "", wrdCookie).statusCode == 400);
            assert(sendHttpRequest(port1, "GET", "/api/reports/export/leaves", "", wrdCookie).statusCode == 200);

            // 3) Exact password whitespace preservation across register, login, changePassword, and createWarden
            assert(sendHttpRequest(port1, "POST", "/api/auth/register",
                                   "{\"name\":\"All Blank\",\"rollNumber\":\"2025BLNK\",\"password\":\"        \"}").statusCode == 400);
            auto spReg = sendHttpRequest(port1, "POST", "/api/auth/register",
                                         "{\"name\":\"Space Student\",\"rollNumber\":\"2025SPC1\",\"password\":\"  SpacePass#1  \"}");
            assert(spReg.statusCode == 201);
            std::string spSid = std::string(parseJsonAssert(spReg.body)["studentId"].s());
            assert(sendHttpRequest(port1, "PATCH", "/api/students/" + spSid + "/approval",
                                   "{\"approve\":true}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);
            // Trimmed password MUST fail; exact whitespace password MUST succeed
            assert(sendHttpRequest(port1, "POST", "/api/auth/login",
                                   "{\"identifier\":\"2025SPC1\",\"password\":\"SpacePass#1\"}").statusCode == 401);
            auto spLogin = sendHttpRequest(port1, "POST", "/api/auth/login",
                                           "{\"identifier\":\"2025SPC1\",\"password\":\"  SpacePass#1  \"}");
            assert(spLogin.statusCode == 200);
            std::string spCookie = extractCookieValue(spLogin.setCookies, "hostelos_session");
            std::string spCsrf = extractCookieValue(spLogin.setCookies, "hostelos_csrf");
            assert(sendHttpRequest(port1, "POST", "/api/me/password",
                                   "{\"currentPassword\":\"  SpacePass#1  \",\"newPassword\":\"  NewPass#2  \"}",
                                   spCookie, spCsrf, spCsrf).statusCode == 200);
            assert(sendHttpRequest(port1, "POST", "/api/auth/login",
                                   "{\"identifier\":\"2025SPC1\",\"password\":\"NewPass#2\"}").statusCode == 401);
            assert(sendHttpRequest(port1, "POST", "/api/auth/login",
                                   "{\"identifier\":\"2025SPC1\",\"password\":\"  NewPass#2  \"}").statusCode == 200);

            auto w2 = sendHttpRequest(port1, "POST", "/api/wardens",
                                      "{\"name\":\"Dr. Second Warden\",\"password\":\"  SecondWrd#1  \"}",
                                      wrdCookie, wrdCsrf, wrdCsrf);
            assert(w2.statusCode == 201);
            std::string wrd2 = std::string(parseJsonAssert(w2.body)["wardenId"].s());
            assert(sendHttpRequest(port1, "POST", "/api/auth/login",
                                   "{\"identifier\":\"" + wrd2 + "\",\"password\":\"SecondWrd#1\"}").statusCode == 401);
            assert(sendHttpRequest(port1, "POST", "/api/auth/login",
                                   "{\"identifier\":\"" + wrd2 + "\",\"password\":\"  SecondWrd#1  \"}").statusCode == 200);
            assert(sendHttpRequest(port1, "PATCH", "/api/users/" + wrd2 + "/active",
                                   "{\"active\":false}", wrdCookie, wrdCsrf, wrdCsrf).statusCode == 200);

            // Cutoff deadline enforcement test: advance clock past 2026-12-19 Lunch cutoff -> late opt-out rejected
            std::time_t lateLunch = 0;
            assert(CsvUtils::parseIsoUtc("2026-12-19T05:00:00Z", lateLunch)); // 10:30 IST > 08:30 IST cutoff
            mockClock.store(lateLunch);
            auto l1Late = sendHttpRequest(port1, "POST", "/api/auth/login",
                                          "{\"identifier\":\"2025CS101\",\"password\":\"PassStudent#1\"}");
            assert(l1Late.statusCode == 200);
            std::string s1LateCookie = extractCookieValue(l1Late.setCookies, "hostelos_session");
            std::string s1LateCsrf = extractCookieValue(l1Late.setCookies, "hostelos_csrf");
            assert(sendHttpRequest(port1, "PUT", "/api/mess/preferences",
                                   "{\"mealDate\":\"2026-12-19\",\"meal\":\"Lunch\",\"attending\":false}",
                                   s1LateCookie, s1LateCsrf, s1LateCsrf).statusCode == 400);
        }

        server.stop();
    }

    // 10. Server Restart Persistence Verification (Port 18082)
    {
        const std::uint16_t port2 = 18082;
        api::ApiServerConfig cfg2;
        cfg2.bindAddress = "127.0.0.1";
        cfg2.port = port2;
        cfg2.dataDir = testDir;
        cfg2.allowedOrigins = { "http://127.0.0.1:" + std::to_string(port2) };

        api::HostelApiServer restarted(cfg2, [&]() { return mockClock.load(); });
        std::string err;
        assert(restarted.initialize(err));
        assert(restarted.startAsync(err));

        auto h = sendHttpRequest(port2, "GET", "/api/health");
        assert(h.statusCode == 200);
        assert(parseJsonAssert(h.body)["bootstrapped"].b());

        auto login2 = sendHttpRequest(port2, "POST", "/api/auth/login",
                                      "{\"identifier\":\"WRD-101\",\"password\":\"WardenApi#1\"}");
        assert(login2.statusCode == 200);
        std::string wCookie2 = extractCookieValue(login2.setCookies, "hostelos_session");
        auto cmps = sendHttpRequest(port2, "GET", "/api/complaints", "", wCookie2);
        assert(cmps.statusCode == 200);
        assert(parseJsonAssert(cmps.body)["complaints"].size() == 2);

        restarted.stop();
    }

    // Regression M-2: Expired session CSRF entries are pruned without affecting active sessions
    {
        std::time_t m2Clock = 0;
        assert(CsvUtils::parseIsoUtc("2026-12-20T00:00:00Z", m2Clock));
        HostelBackend m2Backend(testDir);
        std::string err;
        assert(m2Backend.initialize(err, m2Clock));
        api::ApiServerConfig m2Cfg;
        api::AuthMiddleware m2Auth(m2Backend, m2Cfg);

        AuthSession sShort, sLong;
        assert(m2Backend.login("WRD-101", "WardenApi#1", sShort, m2Clock, 60).ok);
        std::string csrfShort, csrfLong;
        assert(m2Auth.issueCsrfForSession(sShort.token, csrfShort, err, m2Clock));
        assert(m2Auth.csrfTokenCountForTesting() == 1);

        // Advance past sShort TTL (60s) and log in a fresh active session (86400s)
        const std::time_t later = m2Clock + 120;
        assert(m2Backend.login("WRD-101", "WardenApi#1", sLong, later, 86400).ok);
        assert(m2Auth.issueCsrfForSession(sLong.token, csrfLong, err, later));
        // Expired sShort entry must be pruned; active sLong entry remains intact
        assert(m2Auth.csrfTokenCountForTesting() == 1);
        AuthSession validated;
        assert(m2Backend.validateSession(sLong.token, validated, later).ok);
        assert(!m2Backend.validateSession(sShort.token, validated, later).ok);
    }

    fs::remove_all(testDir, ec);
    std::cout << "ALL_API_SERVER_TESTS_PASSED\n";
    return 0;
}
