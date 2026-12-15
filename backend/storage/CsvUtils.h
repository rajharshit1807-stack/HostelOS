#ifndef CSV_UTILS_H
#define CSV_UTILS_H

#include <ctime>
#include <string>
#include <vector>

namespace CsvUtils {

// Escapes a single CSV field according to RFC 4180 (quotes commas, quotes, newlines)
std::string escapeField(const std::string& field);

// Serializes a vector of fields into a single CSV line ending with '\n'
std::string serializeRow(const std::vector<std::string>& fields);

// Parses full CSV text (UTF-8) supporting quoted commas, doubled quotes, and embedded newlines
bool parseContent(const std::string& content,
                  std::vector<std::vector<std::string>>& outRows,
                  std::string& errorMessage);

// Formats a Unix timestamp as ISO 8601 UTC ("YYYY-MM-DDTHH:MM:SSZ"); returns "" if ts <= 0
std::string formatIsoUtc(std::time_t timestamp);

// Parses an ISO 8601 UTC string ("YYYY-MM-DDTHH:MM:SSZ") into std::time_t
bool parseIsoUtc(const std::string& text, std::time_t& outTimestamp);

// Reads an entire file into outContent; sets outExists=false if file does not exist
bool readFile(const std::string& filePath,
              std::string& outContent,
              bool& outExists,
              std::string& errorMessage);

// Safely writes content via a .tmp file and .bak backup of the previous target
bool writeFileSafely(const std::string& filePath,
                     const std::string& content,
                     std::string& errorMessage,
                     bool simulateFailure = false);

} // namespace CsvUtils

#endif
