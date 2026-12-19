#ifndef DISPLAY_FORMAT_H
#define DISPLAY_FORMAT_H

#include <cstdio>
#include <ctime>
#include <string>

// Centralized presentation-layer date/time formatter for HostelOS console output.
// Standard Indian format in Asia/Kolkata (IST, UTC+05:30; no DST):
//   Date:          DD-MM-YYYY
//   Time:          hh:mm AM/PM
//   Date & Time:   DD-MM-YYYY, hh:mm AM/PM
//   Date Range:    DD-MM-YYYY to DD-MM-YYYY
// Internal CSV storage, Unix timestamps, ISO strings, and REST API payloads remain unchanged.
namespace DisplayFormat {

inline constexpr long long IST_OFFSET_SECONDS = 330LL * 60LL;

inline bool toIstTm(std::time_t ts, std::tm& outTm) {
    if (ts <= 0) {
        return false;
    }
    const std::time_t shifted = static_cast<std::time_t>(static_cast<long long>(ts) + IST_OFFSET_SECONDS);
#ifdef _WIN32
    return gmtime_s(&outTm, &shifted) == 0;
#else
    return gmtime_r(&shifted, &outTm) != nullptr;
#endif
}

inline std::string formatDateIST(std::time_t ts, const std::string& fallback = "N/A") {
    std::tm info{};
    if (!toIstTm(ts, info)) {
        return fallback;
    }
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d-%02d-%04d",
                  info.tm_mday, info.tm_mon + 1, info.tm_year + 1900);
    return std::string(buf);
}

inline std::string formatTimeIST(std::time_t ts, const std::string& fallback = "N/A") {
    std::tm info{};
    if (!toIstTm(ts, info)) {
        return fallback;
    }
    const char* suffix = info.tm_hour >= 12 ? "PM" : "AM";
    const int h12 = (info.tm_hour % 12 == 0) ? 12 : (info.tm_hour % 12);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d %s", h12, info.tm_min, suffix);
    return std::string(buf);
}

inline std::string formatDateTimeIST(std::time_t ts, const std::string& fallback = "N/A") {
    std::tm info{};
    if (!toIstTm(ts, info)) {
        return fallback;
    }
    const char* suffix = info.tm_hour >= 12 ? "PM" : "AM";
    const int h12 = (info.tm_hour % 12 == 0) ? 12 : (info.tm_hour % 12);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d-%02d-%04d, %02d:%02d %s",
                  info.tm_mday, info.tm_mon + 1, info.tm_year + 1900,
                  h12, info.tm_min, suffix);
    return std::string(buf);
}

// Converts canonical YYYY-MM-DD into DD-MM-YYYY for human-readable display.
inline std::string formatIsoDateToDisplay(const std::string& ymd) {
    if (ymd.size() == 10 && ymd[4] == '-' && ymd[7] == '-') {
        return ymd.substr(8, 2) + "-" + ymd.substr(5, 2) + "-" + ymd.substr(0, 4);
    }
    return ymd;
}

inline std::string formatDateRangeIST(const std::string& fromYmd, const std::string& toYmd) {
    return formatIsoDateToDisplay(fromYmd) + " to " + formatIsoDateToDisplay(toYmd);
}

} // namespace DisplayFormat

#endif
