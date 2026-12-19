#include "storage/CsvUtils.h"

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace fs = std::filesystem;

namespace {

const std::vector<std::string> KNOWN_JOURNAL_NAMES = {
    ".commit_journal",
    ".room_commit_journal",
    ".mess_commit_journal",
    ".leave_commit_journal",
    ".route_commit_journal",
    ".user_commit_journal"
};

bool isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int daysInMonth(int year, int month) {
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && isLeapYear(year)) {
        return 29;
    }
    return days[month - 1];
}

// Converts a UTC calendar date to days since 1970-01-01 (Howard Hinnant's algorithm)
long long daysFromCivil(int y, unsigned m, unsigned d) {
    y -= (m <= 2);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return static_cast<long long>(era) * 146097LL + static_cast<long long>(doe) - 719468LL;
}

void civilFromDays(long long z, int& outYear, unsigned& outMonth, unsigned& outDay) {
    z += 719468LL;
    const long long era = (z >= 0 ? z : z - 146096LL) / 146097LL;
    const unsigned doe = static_cast<unsigned>(z - era * 146097LL);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const long long y = static_cast<long long>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp + (mp < 10 ? 3 : -9);
    outYear = static_cast<int>(y + (m <= 2));
    outMonth = m;
    outDay = d;
}

bool parseDigits(const std::string& s, std::size_t pos, std::size_t len, int& outVal) {
    if (pos + len > s.size()) {
        return false;
    }
    int val = 0;
    for (std::size_t i = 0; i < len; ++i) {
        unsigned char ch = static_cast<unsigned char>(s[pos + i]);
        if (!std::isdigit(ch)) {
            return false;
        }
        val = val * 10 + (ch - '0');
    }
    outVal = val;
    return true;
}

bool parseDateParts(const std::string& dateStr, int& y, int& m, int& d) {
    if (dateStr.size() != 10 || dateStr[4] != '-' || dateStr[7] != '-') {
        return false;
    }
    if (!parseDigits(dateStr, 0, 4, y) ||
        !parseDigits(dateStr, 5, 2, m) ||
        !parseDigits(dateStr, 8, 2, d)) {
        return false;
    }
    if (y < 1970 || m < 1 || m > 12 || d < 1 || d > daysInMonth(y, m)) {
        return false;
    }
    return true;
}

bool writeRawText(const std::string& path, const std::string& content, std::string& errorMessage) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        errorMessage = "Unable to open file for writing: " + path;
        return false;
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    if (!out.good()) {
        errorMessage = "Write failed for file: " + path;
        return false;
    }
    return true;
}

bool isOwnedKey(const std::string& key, const std::vector<std::string>& ownedKeys) {
    for (const auto& k : ownedKeys) {
        if (k == key) return true;
    }
    return false;
}

bool isPathAllowed(const std::string& path, const std::vector<std::string>& allowedTargets) {
    for (const auto& t : allowedTargets) {
        if (t == path) return true;
    }
    return false;
}

} // namespace

namespace CsvUtils {

std::string escapeField(const std::string& field) {
    bool needsQuotes = false;
    for (char ch : field) {
        if (ch == ',' || ch == '"' || ch == '\n' || ch == '\r') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) {
        return field;
    }

    std::string escaped = "\"";
    for (char ch : field) {
        if (ch == '"') {
            escaped += "\"\"";
        } else {
            escaped += ch;
        }
    }
    escaped += "\"";
    return escaped;
}

std::string escapeFormulaField(const std::string& field) {
    if (!field.empty()) {
        char first = field[0];
        if (first == '=' || first == '+' || first == '-' ||
            first == '@' || first == '\t' || first == '\r') {
            return escapeField("'" + field);
        }
    }
    return escapeField(field);
}

std::string serializeRow(const std::vector<std::string>& fields) {
    std::string line;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i > 0) {
            line += ',';
        }
        line += escapeField(fields[i]);
    }
    line += '\n';
    return line;
}

std::string serializeExportRow(const std::vector<std::string>& fields) {
    std::string line;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i > 0) {
            line += ',';
        }
        line += escapeFormulaField(fields[i]);
    }
    line += '\n';
    return line;
}

bool parseContent(const std::string& content,
                  std::vector<std::vector<std::string>>& outRows,
                  std::string& errorMessage) {
    outRows.clear();
    errorMessage.clear();

    if (content.empty()) {
        return true;
    }

    std::size_t idx = 0;
    if (content.size() >= 3 &&
        static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB &&
        static_cast<unsigned char>(content[2]) == 0xBF) {
        idx = 3;
    }

    std::vector<std::string> currentRow;
    std::string currentField;
    bool inQuotes = false;
    bool justClosedQuote = false;
    bool startedField = false;

    while (idx < content.size()) {
        char ch = content[idx];

        if (inQuotes) {
            if (ch == '"') {
                if (idx + 1 < content.size() && content[idx + 1] == '"') {
                    currentField += '"';
                    idx += 2;
                    continue;
                }
                inQuotes = false;
                justClosedQuote = true;
                ++idx;
                continue;
            }
            if (ch == '\r') {
                if (idx + 1 < content.size() && content[idx + 1] == '\n') {
                    ++idx;
                }
                currentField += '\n';
                ++idx;
                continue;
            }
            currentField += ch;
            ++idx;
            continue;
        }

        if (justClosedQuote) {
            if (ch == ',') {
                currentRow.push_back(currentField);
                currentField.clear();
                justClosedQuote = false;
                startedField = false;
                ++idx;
                continue;
            }
            if (ch == '\r' || ch == '\n') {
                if (ch == '\r' && idx + 1 < content.size() && content[idx + 1] == '\n') {
                    ++idx;
                }
                currentRow.push_back(currentField);
                outRows.push_back(currentRow);
                currentRow.clear();
                currentField.clear();
                justClosedQuote = false;
                startedField = false;
                ++idx;
                continue;
            }
            errorMessage = "Malformed CSV: unexpected character after closing quote.";
            outRows.clear();
            return false;
        }

        if (ch == '"') {
            if (startedField) {
                errorMessage = "Malformed CSV: unexpected quote inside unquoted field.";
                outRows.clear();
                return false;
            }
            inQuotes = true;
            startedField = true;
            ++idx;
            continue;
        }

        if (ch == ',') {
            currentRow.push_back(currentField);
            currentField.clear();
            startedField = false;
            ++idx;
            continue;
        }

        if (ch == '\r' || ch == '\n') {
            if (ch == '\r' && idx + 1 < content.size() && content[idx + 1] == '\n') {
                ++idx;
            }
            currentRow.push_back(currentField);
            outRows.push_back(currentRow);
            currentRow.clear();
            currentField.clear();
            startedField = false;
            ++idx;
            continue;
        }

        startedField = true;
        currentField += ch;
        ++idx;
    }

    if (inQuotes) {
        errorMessage = "Malformed CSV: unclosed quotation mark at end of file.";
        outRows.clear();
        return false;
    }

    if (startedField || justClosedQuote || !currentRow.empty()) {
        currentRow.push_back(currentField);
        outRows.push_back(currentRow);
    }

    return true;
}

std::string formatIsoUtc(std::time_t timestamp) {
    if (timestamp <= 0) {
        return "";
    }
    std::tm utcTm{};
#ifdef _WIN32
    if (gmtime_s(&utcTm, &timestamp) != 0) {
        return "";
    }
#else
    if (gmtime_r(&timestamp, &utcTm) == nullptr) {
        return "";
    }
#endif
    char buffer[24];
    if (std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utcTm) == 0) {
        return "";
    }
    return std::string(buffer);
}

bool parseIsoUtc(const std::string& text, std::time_t& outTimestamp) {
    if (text.size() != 20) {
        return false;
    }
    if (text[4] != '-' || text[7] != '-' || text[10] != 'T' ||
        text[13] != ':' || text[16] != ':' || text[19] != 'Z') {
        return false;
    }

    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
    if (!parseDigits(text, 0, 4, year) ||
        !parseDigits(text, 5, 2, month) ||
        !parseDigits(text, 8, 2, day) ||
        !parseDigits(text, 11, 2, hour) ||
        !parseDigits(text, 14, 2, minute) ||
        !parseDigits(text, 17, 2, second)) {
        return false;
    }

    if (year < 1970 || month < 1 || month > 12) {
        return false;
    }
    if (day < 1 || day > daysInMonth(year, month)) {
        return false;
    }
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59) {
        return false;
    }

    long long days = daysFromCivil(year, static_cast<unsigned>(month), static_cast<unsigned>(day));
    long long epoch = days * 86400LL + hour * 3600LL + minute * 60LL + second;
    if (epoch <= 0) {
        return false;
    }
    outTimestamp = static_cast<std::time_t>(epoch);
    return true;
}

bool isValidDateString(const std::string& dateStr) {
    int y = 0, m = 0, d = 0;
    return parseDateParts(dateStr, y, m, d);
}

bool parseTimeHHMM(const std::string& hhmm, int& outHour, int& outMinute) {
    if (hhmm.size() != 5 || hhmm[2] != ':') {
        return false;
    }
    int h = 0, m = 0;
    if (!parseDigits(hhmm, 0, 2, h) || !parseDigits(hhmm, 3, 2, m)) {
        return false;
    }
    if (h < 0 || h > 23 || m < 0 || m > 59) {
        return false;
    }
    outHour = h;
    outMinute = m;
    return true;
}

std::string formatLocalDate(std::time_t utcTimestamp, int tzOffsetSeconds) {
    long long shifted = static_cast<long long>(utcTimestamp) + static_cast<long long>(tzOffsetSeconds);
    long long days = (shifted >= 0) ? (shifted / 86400LL) : ((shifted - 86399LL) / 86400LL);
    int y = 0;
    unsigned m = 0, d = 0;
    civilFromDays(days, y, m, d);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d-%02u-%02u", y, m, d);
    return std::string(buf);
}

std::string addDaysToDate(const std::string& dateStr, int deltaDays) {
    int y = 0, m = 0, d = 0;
    if (!parseDateParts(dateStr, y, m, d)) {
        return "";
    }
    long long days = daysFromCivil(y, static_cast<unsigned>(m), static_cast<unsigned>(d)) + deltaDays;
    int ny = 0;
    unsigned nm = 0, nd = 0;
    civilFromDays(days, ny, nm, nd);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d-%02u-%02u", ny, nm, nd);
    return std::string(buf);
}

std::string getWeekdayName(const std::string& dateStr) {
    static const char* WEEKDAYS[] = {
        "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
    };
    int y = 0, m = 0, d = 0;
    if (!parseDateParts(dateStr, y, m, d)) {
        return "";
    }
    long long days = daysFromCivil(y, static_cast<unsigned>(m), static_cast<unsigned>(d));
    // 1970-01-01 (days=0) was Thursday (index 4)
    long long w = (days + 4) % 7;
    if (w < 0) w += 7;
    return std::string(WEEKDAYS[w]);
}

bool localDateTimeToUtc(const std::string& dateStr,
                        int dayOffset,
                        int hour,
                        int minute,
                        int tzOffsetSeconds,
                        std::time_t& outUtc) {
    int y = 0, m = 0, d = 0;
    if (!parseDateParts(dateStr, y, m, d)) {
        return false;
    }
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59) {
        return false;
    }
    long long days = daysFromCivil(y, static_cast<unsigned>(m), static_cast<unsigned>(d)) + dayOffset;
    long long localSec = days * 86400LL + hour * 3600LL + minute * 60LL;
    long long utcSec = localSec - static_cast<long long>(tzOffsetSeconds);
    if (utcSec <= 0) {
        return false;
    }
    outUtc = static_cast<std::time_t>(utcSec);
    return true;
}

bool readFile(const std::string& filePath,
              std::string& outContent,
              bool& outExists,
              std::string& errorMessage) {
    outContent.clear();
    errorMessage.clear();

    std::error_code ec;
    outExists = fs::exists(filePath, ec);
    if (ec) {
        errorMessage = "Failed to check file '" + filePath + "': " + ec.message();
        return false;
    }
    if (!outExists) {
        return true;
    }

    std::ifstream in(filePath, std::ios::binary);
    if (!in.is_open()) {
        errorMessage = "Unable to open file for reading: " + filePath;
        return false;
    }

    std::ostringstream ss;
    ss << in.rdbuf();
    if (in.bad()) {
        errorMessage = "I/O error while reading file: " + filePath;
        return false;
    }
    outContent = ss.str();
    return true;
}

bool writeFileSafely(const std::string& filePath,
                     const std::string& content,
                     std::string& errorMessage,
                     bool simulateFailure) {
    errorMessage.clear();
    std::error_code ec;

    fs::path target(filePath);
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            errorMessage = "Failed to create directory for '" + filePath + "': " + ec.message();
            return false;
        }
    }

    if (simulateFailure) {
        errorMessage = "Simulated write failure for '" + filePath + "'.";
        return false;
    }

    std::string tmpPath = filePath + ".tmp";
    std::string bakPath = filePath + ".bak";

    if (!writeRawText(tmpPath, content, errorMessage)) {
        fs::remove(tmpPath, ec);
        return false;
    }

    bool hadOriginal = fs::exists(target, ec);
    if (ec) {
        fs::remove(tmpPath, ec);
        errorMessage = "Unable to inspect target file: " + filePath;
        return false;
    }

    if (hadOriginal) {
        fs::copy_file(target, bakPath, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            fs::remove(tmpPath, ec);
            errorMessage = "Failed to create backup file '" + bakPath + "': " + ec.message();
            return false;
        }
    }

    fs::rename(tmpPath, target, ec);
    if (ec) {
        std::string restoreDetail;
        if (hadOriginal && fs::exists(bakPath)) {
            std::error_code restoreEc;
            fs::copy_file(bakPath, target, fs::copy_options::overwrite_existing, restoreEc);
            if (restoreEc) {
                restoreDetail = " Backup restoration also failed: " + restoreEc.message();
            }
        }
        std::error_code rmEc;
        fs::remove(tmpPath, rmEc);
        errorMessage = "Failed to replace target file '" + filePath + "': " + ec.message() + restoreDetail;
        return false;
    }

    return true;
}

bool parseSettingsFile(const std::string& settingsPath,
                       std::vector<std::pair<std::string, std::string>>& outPairs,
                       std::string& errorMessage) {
    outPairs.clear();
    std::string txt;
    bool ex = false;
    if (!readFile(settingsPath, txt, ex, errorMessage)) {
        return false;
    }
    if (!ex) {
        errorMessage = "Settings file does not exist: " + settingsPath;
        return false;
    }
    if (txt.empty()) {
        errorMessage = "Malformed CSV: '" + settingsPath + "' is empty (missing header).";
        return false;
    }

    std::vector<std::vector<std::string>> rows;
    if (!parseContent(txt, rows, errorMessage)) {
        errorMessage = "In '" + settingsPath + "': " + errorMessage;
        return false;
    }
    if (rows.empty() || rows[0] != std::vector<std::string>{"key", "value"}) {
        errorMessage = "Invalid or missing header in '" + settingsPath + "'.";
        return false;
    }

    std::unordered_set<std::string> seenKeys;
    for (std::size_t r = 1; r < rows.size(); ++r) {
        if (rows[r].size() != 2) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + settingsPath + "'.";
            return false;
        }
        const std::string& key = rows[r][0];
        if (key.empty()) {
            errorMessage = "Empty settings key at row " + std::to_string(r + 1) + " in '" + settingsPath + "'.";
            return false;
        }
        if (seenKeys.count(key) > 0) {
            errorMessage = "Duplicate settings key '" + key + "' in '" + settingsPath + "'.";
            return false;
        }
        seenKeys.insert(key);
        outPairs.push_back({key, rows[r][1]});
    }
    return true;
}

bool restoreOwnedSettingsKeys(const std::string& settingsPath,
                              const std::string& bakPath,
                              const std::vector<std::string>& ownedKeys,
                              bool hadOriginal,
                              std::string& errorMessage) {
    errorMessage.clear();
    std::error_code ec;

    // Write via dedicated recovery temp path so recovery NEVER overwrites its own .bak backup
    auto writeRecoveredSettings = [&](const std::string& content) -> bool {
        std::string recTmp = settingsPath + ".recover.tmp";
        if (!writeRawText(recTmp, content, errorMessage)) {
            fs::remove(recTmp, ec);
            return false;
        }
        fs::rename(recTmp, settingsPath, ec);
        if (ec) {
            std::error_code rmEc;
            fs::remove(recTmp, rmEc);
            errorMessage = "Failed replacing '" + settingsPath + "' during recovery: " + ec.message();
            return false;
        }
        return true;
    };

    std::vector<std::pair<std::string, std::string>> curPairs;
    std::string curErr;
    const bool hasValidCur = fs::exists(settingsPath, ec) && parseSettingsFile(settingsPath, curPairs, curErr);

    if (!hadOriginal) {
        if (!fs::exists(settingsPath, ec)) {
            return true;
        }
        if (!hasValidCur) {
            fs::remove(settingsPath, ec);
            if (ec) {
                errorMessage = "Failed removing partial settings file '" + settingsPath + "': " + ec.message();
                return false;
            }
            return true;
        }
        std::vector<std::pair<std::string, std::string>> kept;
        for (const auto& kv : curPairs) {
            if (!isOwnedKey(kv.first, ownedKeys)) kept.push_back(kv);
        }
        if (kept.empty()) {
            fs::remove(settingsPath, ec);
            return !ec;
        }
        std::string out = serializeRow({"key", "value"});
        for (const auto& kv : kept) {
            out += serializeRow({kv.first, kv.second});
        }
        return writeRecoveredSettings(out);
    }

    if (!fs::exists(bakPath, ec) || ec) {
        errorMessage = "Missing backup '" + bakPath + "'.";
        return false;
    }

    // Validate backup strictly before modifying settings.csv (never copy corrupt backup!)
    std::vector<std::pair<std::string, std::string>> bakPairs;
    std::string bakErr;
    if (!parseSettingsFile(bakPath, bakPairs, bakErr)) {
        errorMessage = "Malformed settings backup '" + bakPath + "': " + bakErr;
        return false;
    }

    if (!hasValidCur) {
        std::string out = serializeRow({"key", "value"});
        for (const auto& kv : bakPairs) {
            out += serializeRow({kv.first, kv.second});
        }
        return writeRecoveredSettings(out);
    }

    // Merge: restore ownedKeys from validated bakPairs, keep all non-owned keys from curPairs
    std::vector<std::pair<std::string, std::string>> merged;
    for (const auto& kv : bakPairs) {
        if (isOwnedKey(kv.first, ownedKeys)) {
            merged.push_back(kv);
        }
    }
    for (const auto& kv : curPairs) {
        if (!isOwnedKey(kv.first, ownedKeys)) {
            merged.push_back(kv);
        }
    }

    std::string out = serializeRow({"key", "value"});
    for (const auto& kv : merged) {
        out += serializeRow({kv.first, kv.second});
    }
    return writeRecoveredSettings(out);
}

bool findUnresolvedOtherJournal(const std::string& dataDir,
                                const std::string& ownJournalFilename,
                                std::string& outOtherJournalPath,
                                std::string& errorMessage) {
    outOtherJournalPath.clear();
    errorMessage.clear();
    std::error_code ec;
    for (const std::string& name : KNOWN_JOURNAL_NAMES) {
        if (name == ownJournalFilename) continue;
        std::string candidate = dataDir + "/" + name;
        if (fs::exists(candidate, ec)) {
            if (ec) {
                errorMessage = "Failed checking journal '" + candidate + "': " + ec.message();
                return false;
            }
            outOtherJournalPath = candidate;
            return true;
        }
        if (ec) {
            errorMessage = "Failed checking journal '" + candidate + "': " + ec.message();
            return false;
        }
    }
    return true;
}

bool recoverTransactionJournal(const std::string& journalPath,
                               const std::string& settingsPath,
                               const std::vector<std::string>& allowedTargets,
                               const std::vector<std::string>& ownedSettingsKeys,
                               const std::string& expectedSettingsBakPath,
                               bool simulateBackupRestoreFailure,
                               std::string& errorMessage) {
    errorMessage.clear();
    std::error_code ec;
    if (!fs::exists(journalPath, ec)) {
        return !ec ? true : (errorMessage = "Failed to inspect journal: " + ec.message(), false);
    }

    std::string journalContent;
    bool exists = false;
    if (!readFile(journalPath, journalContent, exists, errorMessage)) {
        return false;
    }

    std::istringstream iss(journalContent);
    std::string line;
    std::string state;
    struct JournalTarget {
        std::string target;
        bool hadOriginal = false;
        std::string bakPath;
    };
    std::vector<JournalTarget> entries;

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) continue;
        if (line.compare(0, 6, "STATE=") == 0) {
            state = line.substr(6);
            continue;
        }

        // Support both 3-field (target|hadOriginal|bakPath) and legacy 2-field (target|hadOriginal)
        std::size_t firstSep = line.find('|');
        if (firstSep == std::string::npos) {
            errorMessage = "Malformed commit journal entry in '" + journalPath + "'.";
            return false;
        }
        std::string targetPath = line.substr(0, firstSep);
        if (!isPathAllowed(targetPath, allowedTargets)) {
            errorMessage = "Security/integrity error: unexpected file path '" + targetPath +
                           "' in journal '" + journalPath + "'.";
            return false;
        }

        std::string rest = line.substr(firstSep + 1);
        std::size_t secondSep = rest.find('|');
        std::string flag;
        std::string bakPath;
        if (secondSep == std::string::npos) {
            flag = rest;
            bakPath = targetPath + ".bak";
        } else {
            flag = rest.substr(0, secondSep);
            bakPath = rest.substr(secondSep + 1);
        }

        if (flag != "0" && flag != "1") {
            errorMessage = "Malformed commit journal flag in '" + journalPath + "'.";
            return false;
        }
        if (targetPath == settingsPath) {
            if (bakPath != settingsPath + ".bak" && bakPath != expectedSettingsBakPath) {
                errorMessage = "Invalid settings backup path '" + bakPath + "' in journal '" + journalPath + "'.";
                return false;
            }
        } else if (bakPath != targetPath + ".bak") {
            errorMessage = "Invalid backup path '" + bakPath + "' in journal '" + journalPath + "'.";
            return false;
        }

        entries.push_back(JournalTarget{targetPath, flag == "1", bakPath});
    }

    if ((state != "PREPARED" && state != "COMMITTING") || entries.empty()) {
        errorMessage = "Corrupted commit journal state in '" + journalPath + "'.";
        return false;
    }

    if (state == "COMMITTING") {
        for (const auto& entry : entries) {
            if (entry.hadOriginal && (!fs::exists(entry.bakPath, ec) || ec)) {
                errorMessage = "Interrupted commit recovery failed: missing backup '" + entry.bakPath + "'.";
                return false;
            }
            if (entry.hadOriginal && simulateBackupRestoreFailure) {
                errorMessage = "Interrupted commit recovery failed: simulated backup restore failure for '" +
                               entry.target + "'.";
                return false;
            }
            if (entry.target == settingsPath) {
                if (!restoreOwnedSettingsKeys(settingsPath, entry.bakPath, ownedSettingsKeys,
                                              entry.hadOriginal, errorMessage)) {
                    errorMessage = "Interrupted commit recovery failed for '" + settingsPath +
                                   "': " + errorMessage;
                    return false;
                }
                continue;
            }
            if (entry.hadOriginal) {
                fs::copy_file(entry.bakPath, entry.target, fs::copy_options::overwrite_existing, ec);
                if (ec) {
                    errorMessage = "Interrupted commit recovery failed restoring '" +
                                   entry.target + "' from '" + entry.bakPath + "': " + ec.message();
                    return false;
                }
            } else if (fs::exists(entry.target, ec)) {
                fs::remove(entry.target, ec);
                if (ec) {
                    errorMessage = "Interrupted commit recovery failed removing partial '" +
                                   entry.target + "': " + ec.message();
                    return false;
                }
            }
        }
    }

    // Remove .tmp and journal ONLY after all targets are safely recovered
    for (const auto& entry : entries) {
        fs::remove(entry.target + ".tmp", ec);
        if (entry.target == settingsPath) {
            fs::remove(expectedSettingsBakPath + ".tmp", ec);
            // Also clean matching scoped .tmp if used
            std::size_t pos = entry.bakPath.rfind(".bak");
            if (pos != std::string::npos) {
                fs::remove(entry.bakPath.substr(0, pos) + ".tmp", ec);
            }
        }
    }
    fs::remove(journalPath, ec);
    if (ec) {
        errorMessage = "Recovered files, but failed to remove commit journal '" +
                       journalPath + "': " + ec.message();
        return false;
    }
    return true;
}

bool executeStagedCommit(const std::string& dataDir,
                         const std::string& ownJournalFilename,
                         const std::string& settingsPath,
                         const std::vector<StagedFileSpec>& files,
                         const std::vector<std::string>& ownedSettingsKeys,
                         bool simulateWriteFailure,
                         bool simulateMidCommitCrash,
                         bool simulateBackupRestoreFailure,
                         std::string& errorMessage) {
    errorMessage.clear();
    std::error_code ec;

    std::string otherJournal;
    if (!findUnresolvedOtherJournal(dataDir, ownJournalFilename, otherJournal, errorMessage)) {
        return false;
    }
    if (!otherJournal.empty()) {
        errorMessage = "Cannot modify shared settings while another transaction journal is unresolved: " +
                       otherJournal;
        return false;
    }

    if (simulateWriteFailure) {
        errorMessage = "Simulated file write failure; existing CSV files left untouched.";
        return false;
    }

    struct RuntimeFile {
        StagedFileSpec spec;
        bool hadOriginal = false;
        bool committed = false;
    };
    std::vector<RuntimeFile> runtimeFiles;
    runtimeFiles.reserve(files.size());
    for (const auto& s : files) {
        runtimeFiles.push_back(RuntimeFile{s, false, false});
    }

    for (auto& f : runtimeFiles) {
        if (!writeRawText(f.spec.tmpPath, f.spec.content, errorMessage)) {
            for (const auto& cleanup : runtimeFiles) {
                fs::remove(cleanup.spec.tmpPath, ec);
            }
            return false;
        }
        f.hadOriginal = fs::exists(f.spec.targetPath, ec);
        if (ec) {
            errorMessage = "Unable to inspect target file '" + f.spec.targetPath + "': " + ec.message();
            for (const auto& cleanup : runtimeFiles) {
                fs::remove(cleanup.spec.tmpPath, ec);
            }
            return false;
        }
        if (f.hadOriginal) {
            fs::copy_file(f.spec.targetPath, f.spec.bakPath, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                errorMessage = "Failed to create backup '" + f.spec.bakPath + "': " + ec.message();
                for (const auto& cleanup : runtimeFiles) {
                    fs::remove(cleanup.spec.tmpPath, ec);
                }
                return false;
            }
        }
    }

    std::string journalPath = dataDir + "/" + ownJournalFilename;
    auto buildJournal = [&](const std::string& state) {
        std::string j = "STATE=" + state + "\n";
        for (const auto& f : runtimeFiles) {
            j += f.spec.targetPath + "|" + (f.hadOriginal ? "1" : "0") + "|" + f.spec.bakPath + "\n";
        }
        return j;
    };

    if (!writeRawText(journalPath, buildJournal("PREPARED"), errorMessage) ||
        !writeRawText(journalPath, buildJournal("COMMITTING"), errorMessage)) {
        for (const auto& cleanup : runtimeFiles) {
            fs::remove(cleanup.spec.tmpPath, ec);
        }
        fs::remove(journalPath, ec);
        return false;
    }

    for (std::size_t i = 0; i < runtimeFiles.size(); ++i) {
        auto& f = runtimeFiles[i];
        if (simulateMidCommitCrash && i == 1) {
            errorMessage = "Simulated mid-commit crash after replacing '" +
                           runtimeFiles[0].spec.targetPath +
                           "'; commit journal preserved for startup recovery.";
            return false;
        }

        fs::rename(f.spec.tmpPath, f.spec.targetPath, ec);
        if (ec) {
            std::string commitErr = "Commit failed for '" + f.spec.targetPath + "': " + ec.message();
            bool rollbackOk = true;
            std::string rollbackErr;

            for (const auto& rollback : runtimeFiles) {
                if (!rollback.committed) continue;
                std::error_code rbEc;
                if (rollback.spec.targetPath == settingsPath) {
                    if (rollback.hadOriginal && simulateBackupRestoreFailure) {
                        rollbackOk = false;
                        rollbackErr += " Simulated backup restore failure for '" + settingsPath + "'.";
                        continue;
                    }
                    std::string rErr;
                    if (!restoreOwnedSettingsKeys(settingsPath, rollback.spec.bakPath,
                                                  ownedSettingsKeys, rollback.hadOriginal, rErr)) {
                        rollbackOk = false;
                        rollbackErr += " " + rErr;
                    }
                    continue;
                }
                if (rollback.hadOriginal) {
                    if (!fs::exists(rollback.spec.bakPath, rbEc) || rbEc || simulateBackupRestoreFailure) {
                        rollbackOk = false;
                        rollbackErr += " Backup restore failure for '" + rollback.spec.targetPath + "'.";
                        continue;
                    }
                    fs::copy_file(rollback.spec.bakPath, rollback.spec.targetPath,
                                  fs::copy_options::overwrite_existing, rbEc);
                    if (rbEc) {
                        rollbackOk = false;
                        rollbackErr += " Failed restoring '" + rollback.spec.targetPath + "': " + rbEc.message() + ".";
                    }
                } else {
                    fs::remove(rollback.spec.targetPath, rbEc);
                    if (rbEc) {
                        rollbackOk = false;
                        rollbackErr += " Failed removing '" + rollback.spec.targetPath + "': " + rbEc.message() + ".";
                    }
                }
            }

            for (const auto& cleanup : runtimeFiles) {
                fs::remove(cleanup.spec.tmpPath, ec);
            }

            if (rollbackOk) {
                fs::remove(journalPath, ec);
                errorMessage = commitErr + " Rolled back committed files from backup.";
            } else {
                errorMessage = commitErr + " CRITICAL: Backup restoration failed:" + rollbackErr;
            }
            return false;
        }
        f.committed = true;
    }

    fs::remove(journalPath, ec);
    return true;
}

} // namespace CsvUtils
