#include "storage/CsvUtils.h"

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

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

bool parseContent(const std::string& content,
                  std::vector<std::vector<std::string>>& outRows,
                  std::string& errorMessage) {
    outRows.clear();
    errorMessage.clear();

    if (content.empty()) {
        return true;
    }

    std::size_t idx = 0;
    // Strip optional UTF-8 BOM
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
                // Escaped quote "" inside quoted field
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
                // Normalize CRLF inside quoted field to '\n'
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

        // Not inside quotes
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

    // Flush trailing row if file did not end with a newline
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
    std::tm* utcTm = std::gmtime(&timestamp);
    if (utcTm == nullptr) {
        return "";
    }
    char buffer[24];
    if (std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", utcTm) == 0) {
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

    {
        std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            errorMessage = "Unable to create temporary file: " + tmpPath;
            return false;
        }
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            fs::remove(tmpPath, ec);
            errorMessage = "Failed writing data to temporary file: " + tmpPath;
            return false;
        }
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

} // namespace CsvUtils
