#include "storage/RouteRepository.h"
#include "storage/CsvUtils.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <limits>
#include <unordered_set>

namespace fs = std::filesystem;

namespace {

const std::vector<std::string> NODES_HEADER = {"nodeId", "name", "type"};
const std::vector<std::string> EDGES_HEADER = {"fromNodeId", "toNodeId", "distanceMetres"};

const std::vector<std::string> ROUTE_OWNED_SETTING_KEYS = {
    "nextNodeNum"
};

bool isRouteOwnedSettingKey(const std::string& key) {
    for (const auto& k : ROUTE_OWNED_SETTING_KEYS) {
        if (k == key) return true;
    }
    return false;
}

bool parsePositiveLongLong(const std::string& s, long long& outVal) {
    if (s.empty()) return false;
    long long val = 0;
    const long long maxAllowed = std::numeric_limits<long long>::max();
    for (char ch : s) {
        unsigned char uch = static_cast<unsigned char>(ch);
        if (!std::isdigit(uch)) {
            return false;
        }
        int digit = uch - '0';
        if (val > (maxAllowed - digit) / 10) {
            return false;
        }
        val = val * 10 + digit;
    }
    if (val <= 0) return false;
    outVal = val;
    return true;
}

bool parsePositiveInt(const std::string& s, int& outVal) {
    long long val = 0;
    if (!parsePositiveLongLong(s, val) || val > 1000000000LL) {
        return false;
    }
    outVal = static_cast<int>(val);
    return true;
}

int extractIdSuffix(const std::string& id, const std::string& prefix) {
    if (id.size() <= prefix.size() || id.compare(0, prefix.size(), prefix) != 0) {
        return 0;
    }
    int num = 0;
    if (!parsePositiveInt(id.substr(prefix.size()), num)) {
        return 0;
    }
    return num;
}

bool csvHasDataRows(const std::string& path,
                    const std::vector<std::string>& expectedHeader,
                    bool& outHasRows,
                    std::string& errorMessage) {
    outHasRows = false;
    std::string text;
    bool exists = false;
    if (!CsvUtils::readFile(path, text, exists, errorMessage)) {
        return false;
    }
    if (!exists) return true;
    if (text.empty()) {
        errorMessage = "Malformed CSV: '" + path + "' is empty (missing header).";
        return false;
    }
    std::vector<std::vector<std::string>> rows;
    if (!CsvUtils::parseContent(text, rows, errorMessage)) {
        errorMessage = "In '" + path + "': " + errorMessage;
        return false;
    }
    if (rows.empty() || rows[0] != expectedHeader) {
        errorMessage = "Invalid CSV header in '" + path + "'.";
        return false;
    }
    outHasRows = rows.size() > 1;
    return true;
}

} // namespace

RouteRepository::RouteRepository(const std::string& dataDir)
    : dataDir(dataDir),
      simulateWriteFailureFlag(false),
      simulateMidCommitCrashFlag(false),
      simulateBackupRestoreFailureFlag(false) {}

std::string RouteRepository::nodesPath() const { return dataDir + "/campus_nodes.csv"; }
std::string RouteRepository::edgesPath() const { return dataDir + "/campus_edges.csv"; }
std::string RouteRepository::settingsPath() const { return dataDir + "/settings.csv"; }
std::string RouteRepository::journalPath() const { return dataDir + "/.route_commit_journal"; }

void RouteRepository::setSimulateWriteFailure(bool shouldFail) {
    simulateWriteFailureFlag = shouldFail;
}

void RouteRepository::setSimulateMidCommitCrash(bool shouldCrash) {
    simulateMidCommitCrashFlag = shouldCrash;
}

void RouteRepository::setSimulateBackupRestoreFailure(bool shouldFail) {
    simulateBackupRestoreFailureFlag = shouldFail;
}

std::string RouteRepository::serializeNodes(const std::vector<CampusNode>& nodes) {
    std::string out = CsvUtils::serializeRow(NODES_HEADER);
    for (const CampusNode& n : nodes) {
        out += CsvUtils::serializeRow({n.getNodeId(), n.getName(), n.getType()});
    }
    return out;
}

std::string RouteRepository::serializeEdges(const std::vector<CampusEdge>& edges) {
    std::string out = CsvUtils::serializeRow(EDGES_HEADER);
    for (const CampusEdge& e : edges) {
        out += CsvUtils::serializeRow({
            e.getFromNodeId(),
            e.getToNodeId(),
            std::to_string(e.getDistanceMetres())
        });
    }
    return out;
}

std::string RouteRepository::serializeSettings(
    int nextNodeNum,
    const std::vector<std::pair<std::string, std::string>>& extraSettings) {
    std::string out = CsvUtils::serializeRow({"key", "value"});
    for (const auto& kv : extraSettings) {
        out += CsvUtils::serializeRow({kv.first, kv.second});
    }
    out += CsvUtils::serializeRow({"nextNodeNum", std::to_string(nextNodeNum)});
    return out;
}

bool RouteRepository::readExtraSettingsFromDisk(
    std::vector<std::pair<std::string, std::string>>& outExtra,
    std::string& errorMessage) const {
    outExtra.clear();
    std::error_code ec;
    if (!fs::exists(settingsPath(), ec)) {
        return true;
    }
    std::vector<std::pair<std::string, std::string>> allPairs;
    if (!CsvUtils::parseSettingsFile(settingsPath(), allPairs, errorMessage)) {
        return false;
    }
    for (const auto& kv : allPairs) {
        if (!isRouteOwnedSettingKey(kv.first)) {
            outExtra.push_back(kv);
        }
    }
    return true;
}

bool RouteRepository::recoverPendingTransaction(std::string& errorMessage) const {
    const std::vector<std::string> permittedTargets = {
        nodesPath(), edgesPath(), settingsPath()
    };
    return CsvUtils::recoverTransactionJournal(
        journalPath(),
        settingsPath(),
        permittedTargets,
        ROUTE_OWNED_SETTING_KEYS,
        settingsPath() + ".route.bak",
        simulateBackupRestoreFailureFlag,
        errorMessage);
}

bool RouteRepository::initializeMissingFiles(std::string& errorMessage) const {
    errorMessage.clear();
    std::error_code ec;
    fs::create_directories(dataDir, ec);
    if (ec) {
        errorMessage = "Failed to create data directory '" + dataDir + "': " + ec.message();
        return false;
    }

    const bool hasNodes = fs::exists(nodesPath(), ec);
    const bool hasEdges = fs::exists(edgesPath(), ec);
    const bool hasSettings = fs::exists(settingsPath(), ec);

    if (!hasNodes && hasEdges) {
        bool edgesHaveRows = false;
        if (!csvHasDataRows(edgesPath(), EDGES_HEADER, edgesHaveRows, errorMessage)) {
            return false;
        }
        if (edgesHaveRows) {
            errorMessage = "Inconsistency error: '" + edgesPath() +
                           "' has edges, but '" + nodesPath() + "' is missing.";
            return false;
        }
    }

    if (!hasNodes && !CsvUtils::writeFileSafely(nodesPath(), CsvUtils::serializeRow(NODES_HEADER), errorMessage)) {
        return false;
    }
    if (!hasEdges && !CsvUtils::writeFileSafely(edgesPath(), CsvUtils::serializeRow(EDGES_HEADER), errorMessage)) {
        return false;
    }
    if (!hasSettings) {
        std::string otherJournal;
        if (!CsvUtils::findUnresolvedOtherJournal(dataDir, ".route_commit_journal", otherJournal, errorMessage)) {
            return false;
        }
        if (!otherJournal.empty()) {
            errorMessage = "Cannot initialize settings.csv while another transaction journal is unresolved: " +
                           otherJournal;
            return false;
        }
        if (!CsvUtils::writeFileSafely(settingsPath(), serializeSettings(101, {}), errorMessage)) {
            return false;
        }
    }
    return true;
}

bool RouteRepository::loadAll(std::vector<CampusNode>& outNodes,
                              std::vector<CampusEdge>& outEdges,
                              int& outNextNodeNum,
                              std::string& errorMessage) const {
    errorMessage.clear();
    if (!recoverPendingTransaction(errorMessage)) {
        return false;
    }
    if (!initializeMissingFiles(errorMessage)) {
        return false;
    }

    auto readAndParse = [&](const std::string& path,
                            const std::vector<std::string>& expectedHeader,
                            std::vector<std::vector<std::string>>& outRows) -> bool {
        std::string text;
        bool exists = false;
        if (!CsvUtils::readFile(path, text, exists, errorMessage)) {
            return false;
        }
        if (!exists || text.empty()) {
            errorMessage = "Malformed CSV: '" + path + "' is empty (missing header).";
            return false;
        }
        if (!CsvUtils::parseContent(text, outRows, errorMessage)) {
            errorMessage = "In '" + path + "': " + errorMessage;
            return false;
        }
        if (outRows.empty() || outRows[0] != expectedHeader) {
            errorMessage = "Invalid CSV header in '" + path + "'.";
            return false;
        }
        return true;
    };

    // 1. campus_nodes.csv
    std::vector<std::vector<std::string>> nodeRows;
    if (!readAndParse(nodesPath(), NODES_HEADER, nodeRows)) return false;

    std::vector<CampusNode> tempNodes;
    std::unordered_set<std::string> seenNodeIds;
    std::unordered_set<std::string> seenNodeNames;
    int maxNodeNum = 100;

    auto normalizeLower = [](const std::string& text) {
        std::string s;
        for (char ch : text) {
            s += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        return s;
    };

    for (std::size_t r = 1; r < nodeRows.size(); ++r) {
        const auto& row = nodeRows[r];
        if (row.size() != NODES_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + nodesPath() + "'.";
            return false;
        }
        CampusNode node(row[0], row[1], row[2]);
        if (!node.isValid()) {
            errorMessage = "Invalid campus node on row " + std::to_string(r + 1) + " in '" + nodesPath() + "'.";
            return false;
        }
        if (seenNodeIds.count(node.getNodeId()) > 0) {
            errorMessage = "Duplicate nodeId '" + node.getNodeId() + "' in '" + nodesPath() + "'.";
            return false;
        }
        std::string normName = normalizeLower(node.getName());
        if (seenNodeNames.count(normName) > 0) {
            errorMessage = "Duplicate node name '" + node.getName() + "' in '" + nodesPath() + "'.";
            return false;
        }
        seenNodeIds.insert(node.getNodeId());
        seenNodeNames.insert(normName);
        tempNodes.push_back(node);
        maxNodeNum = std::max(maxNodeNum, extractIdSuffix(node.getNodeId(), "NODE-"));
    }

    // 2. campus_edges.csv
    std::vector<std::vector<std::string>> edgeRows;
    if (!readAndParse(edgesPath(), EDGES_HEADER, edgeRows)) return false;

    std::vector<CampusEdge> tempEdges;
    std::unordered_set<std::string> seenEdgeKeys;
    for (std::size_t r = 1; r < edgeRows.size(); ++r) {
        const auto& row = edgeRows[r];
        if (row.size() != EDGES_HEADER.size()) {
            errorMessage = "Malformed row " + std::to_string(r + 1) + " in '" + edgesPath() + "'.";
            return false;
        }
        long long dist = 0;
        if (!parsePositiveLongLong(row[2], dist)) {
            errorMessage = "Invalid distanceMetres on row " + std::to_string(r + 1) + " in '" + edgesPath() + "'.";
            return false;
        }
        if (seenNodeIds.count(row[0]) == 0 || seenNodeIds.count(row[1]) == 0) {
            errorMessage = "Edge on row " + std::to_string(r + 1) + " references unknown campus node.";
            return false;
        }
        CampusEdge edge(row[0], row[1], dist);
        if (!edge.isValid()) {
            errorMessage = "Invalid campus edge on row " + std::to_string(r + 1) + " in '" + edgesPath() + "'.";
            return false;
        }
        if (seenEdgeKeys.count(edge.getCanonicalKey()) > 0) {
            errorMessage = "Duplicate undirected campus edge (" + edge.getFromNodeId() +
                           " <-> " + edge.getToNodeId() + ") in '" + edgesPath() + "'.";
            return false;
        }
        seenEdgeKeys.insert(edge.getCanonicalKey());
        tempEdges.push_back(edge);
    }

    // 3. settings.csv
    std::vector<std::pair<std::string, std::string>> allSettings;
    if (!CsvUtils::parseSettingsFile(settingsPath(), allSettings, errorMessage)) {
        return false;
    }

    int persistedNext = 101;
    std::vector<std::pair<std::string, std::string>> extraSettings;
    for (const auto& kv : allSettings) {
        if (kv.first == "nextNodeNum") {
            if (!parsePositiveInt(kv.second, persistedNext)) {
                errorMessage = "Invalid nextNodeNum in '" + settingsPath() + "'.";
                return false;
            }
        } else {
            extraSettings.push_back(kv);
        }
    }

    cachedExtraSettings = extraSettings;
    outNodes.swap(tempNodes);
    outEdges.swap(tempEdges);
    outNextNodeNum = std::max(persistedNext, maxNodeNum + 1);
    return true;
}

bool RouteRepository::saveAll(const std::vector<CampusNode>& nodes,
                              const std::vector<CampusEdge>& edges,
                              int nextNodeNum,
                              std::string& errorMessage) const {
    errorMessage.clear();
    std::error_code ec;
    fs::create_directories(dataDir, ec);
    if (ec) {
        errorMessage = "Failed to create data directory '" + dataDir + "': " + ec.message();
        return false;
    }

    if (!recoverPendingTransaction(errorMessage)) {
        return false;
    }

    std::string otherJournal;
    if (!CsvUtils::findUnresolvedOtherJournal(dataDir, ".route_commit_journal", otherJournal, errorMessage)) {
        return false;
    }
    if (!otherJournal.empty()) {
        errorMessage = "Cannot modify shared settings while another transaction journal is unresolved: " +
                       otherJournal;
        return false;
    }

    std::vector<std::pair<std::string, std::string>> extraSettings = cachedExtraSettings;
    if (fs::exists(settingsPath(), ec)) {
        std::vector<std::pair<std::string, std::string>> diskExtra;
        if (!readExtraSettingsFromDisk(diskExtra, errorMessage)) {
            return false;
        }
        extraSettings = diskExtra;
        cachedExtraSettings = diskExtra;
    }

    const std::vector<CsvUtils::StagedFileSpec> files = {
        {nodesPath(), nodesPath() + ".tmp", nodesPath() + ".bak", serializeNodes(nodes)},
        {edgesPath(), edgesPath() + ".tmp", edgesPath() + ".bak", serializeEdges(edges)},
        {settingsPath(), settingsPath() + ".route.tmp", settingsPath() + ".route.bak",
         serializeSettings(nextNodeNum, extraSettings)}
    };

    return CsvUtils::executeStagedCommit(
        dataDir,
        ".route_commit_journal",
        settingsPath(),
        files,
        ROUTE_OWNED_SETTING_KEYS,
        simulateWriteFailureFlag,
        simulateMidCommitCrashFlag,
        simulateBackupRestoreFailureFlag,
        errorMessage);
}
