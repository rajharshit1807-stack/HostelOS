#ifndef ROUTE_REPOSITORY_H
#define ROUTE_REPOSITORY_H

#include <string>
#include <utility>
#include <vector>
#include "models/CampusEdge.h"
#include "models/CampusNode.h"

// Handles CSV persistence for campus_nodes.csv, campus_edges.csv, and nextNodeNum in settings.csv
// using .route_commit_journal and repository-scoped settings backup/temp files.
class RouteRepository {
private:
    std::string dataDir;
    mutable std::vector<std::pair<std::string, std::string>> cachedExtraSettings;

    bool simulateWriteFailureFlag;
    bool simulateMidCommitCrashFlag;
    bool simulateBackupRestoreFailureFlag;

    std::string nodesPath() const;
    std::string edgesPath() const;
    std::string settingsPath() const;
    std::string journalPath() const;

    bool readExtraSettingsFromDisk(std::vector<std::pair<std::string, std::string>>& outExtra,
                                   std::string& errorMessage) const;
    bool recoverPendingTransaction(std::string& errorMessage) const;

public:
    explicit RouteRepository(const std::string& dataDir = "data");

    void setSimulateWriteFailure(bool shouldFail);
    void setSimulateMidCommitCrash(bool shouldCrash);
    void setSimulateBackupRestoreFailure(bool shouldFail);

    static std::string serializeNodes(const std::vector<CampusNode>& nodes);
    static std::string serializeEdges(const std::vector<CampusEdge>& edges);
    static std::string serializeSettings(int nextNodeNum,
                                         const std::vector<std::pair<std::string, std::string>>& extraSettings);

    bool initializeMissingFiles(std::string& errorMessage) const;

    bool loadAll(std::vector<CampusNode>& outNodes,
                 std::vector<CampusEdge>& outEdges,
                 int& outNextNodeNum,
                 std::string& errorMessage) const;

    bool saveAll(const std::vector<CampusNode>& nodes,
                 const std::vector<CampusEdge>& edges,
                 int nextNodeNum,
                 std::string& errorMessage) const;
};

#endif
