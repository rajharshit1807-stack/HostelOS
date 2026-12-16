#ifndef CSV_UTILS_H
#define CSV_UTILS_H

#include <ctime>
#include <string>
#include <utility>
#include <vector>

namespace CsvUtils {

// Escapes a single CSV field according to RFC 4180 (quotes commas, quotes, newlines)
std::string escapeField(const std::string& field);

// Sanitizes spreadsheet formula injection (=, +, -, @, tab, CR) before CSV escaping (for exports)
std::string escapeFormulaField(const std::string& field);

// Serializes a vector of fields into a single CSV line ending with '\n'
std::string serializeRow(const std::vector<std::string>& fields);

// Serializes an export row with spreadsheet formula-injection protection
std::string serializeExportRow(const std::vector<std::string>& fields);

// Parses full CSV text (UTF-8) supporting quoted commas, doubled quotes, and embedded newlines
bool parseContent(const std::string& content,
                  std::vector<std::vector<std::string>>& outRows,
                  std::string& errorMessage);

// Formats a Unix timestamp as ISO 8601 UTC ("YYYY-MM-DDTHH:MM:SSZ"); returns "" if ts <= 0
std::string formatIsoUtc(std::time_t timestamp);

// Parses an ISO 8601 UTC string ("YYYY-MM-DDTHH:MM:SSZ") into std::time_t
bool parseIsoUtc(const std::string& text, std::time_t& outTimestamp);

// Date/time helpers using explicit hostel timezone offset (Asia/Kolkata = +19800s = +05:30)
bool isValidDateString(const std::string& dateStr);
bool parseTimeHHMM(const std::string& hhmm, int& outHour, int& outMinute);
std::string formatLocalDate(std::time_t utcTimestamp, int tzOffsetSeconds = 19800);
std::string addDaysToDate(const std::string& dateStr, int deltaDays);
std::string getWeekdayName(const std::string& dateStr);
bool localDateTimeToUtc(const std::string& dateStr,
                        int dayOffset,
                        int hour,
                        int minute,
                        int tzOffsetSeconds,
                        std::time_t& outUtc);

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

// Parses settings.csv rejecting malformed rows and duplicate keys
bool parseSettingsFile(const std::string& settingsPath,
                       std::vector<std::pair<std::string, std::string>>& outPairs,
                       std::string& errorMessage);

// Restores only ownedKeys in settings.csv from bakPath while preserving all other keys.
// Rejects malformed backups and never overwrites bakPath during recovery.
bool restoreOwnedSettingsKeys(const std::string& settingsPath,
                              const std::string& bakPath,
                              const std::vector<std::string>& ownedKeys,
                              bool hadOriginal,
                              std::string& errorMessage);

// Checks if any OTHER module repository has an unresolved commit journal in dataDir
bool findUnresolvedOtherJournal(const std::string& dataDir,
                                const std::string& ownJournalFilename,
                                std::string& outOtherJournalPath,
                                std::string& errorMessage);

// Recovers a pending transaction journal for a repository (supports 2-field and 3-field formats)
bool recoverTransactionJournal(const std::string& journalPath,
                               const std::string& settingsPath,
                               const std::vector<std::string>& allowedTargets,
                               const std::vector<std::string>& ownedSettingsKeys,
                               const std::string& expectedSettingsBakPath,
                               bool simulateBackupRestoreFailure,
                               std::string& errorMessage);

struct StagedFileSpec {
    std::string targetPath;
    std::string tmpPath;
    std::string bakPath;
    std::string content;
};

// Executes a multi-file staged commit with PREPARED/COMMITTING journal, scoped backups, and rollback
bool executeStagedCommit(const std::string& dataDir,
                         const std::string& ownJournalFilename,
                         const std::string& settingsPath,
                         const std::vector<StagedFileSpec>& files,
                         const std::vector<std::string>& ownedSettingsKeys,
                         bool simulateWriteFailure,
                         bool simulateMidCommitCrash,
                         bool simulateBackupRestoreFailure,
                         std::string& errorMessage);

} // namespace CsvUtils

#endif
