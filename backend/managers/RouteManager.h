#ifndef ROUTE_MANAGER_H
#define ROUTE_MANAGER_H

#include <string>
#include <unordered_set>
#include <vector>
#include "dsa/CampusGraph.h"
#include "dsa/ComplaintHashTable.h"
#include "managers/RoomManager.h"
#include "models/CampusEdge.h"
#include "models/CampusNode.h"
#include "storage/RouteRepository.h"

/*
 * Central service layer for PRD v2.0 Campus Route Optimization (ROUTE-01..03):
 * - Warden-restricted configuration of campus vertices and weighted undirected edges.
 * - Dijkstra shortest-path queries for Wardens (including maintenance office to complaint hostel block).
 * - Preserves referential integrity against linked HostelBlock::nodeId records.
 */
class RouteManager {
private:
    CampusGraph graph;
    ComplaintHashTable<std::string> normalizedNameToNodeId;

    std::unordered_set<std::string> knownWardenIds;
    RouteRepository repository;
    int nextNodeNum;
    bool initialized;

    static bool isBlank(const std::string& text);
    static std::string normalizeText(const std::string& text);
    std::string generateNodeId();

    bool rebuildIndex(std::string& errorMessage);

    bool saveStateWithRollback(const std::vector<CampusNode>& prevNodes,
                               const std::vector<CampusEdge>& prevEdges,
                               int prevNextNodeNum,
                               std::string& errorMessage);

public:
    explicit RouteManager(const std::string& dataDir = "data");

    bool initialize(std::string& errorMessage);
    bool isInitialized() const;

    void registerKnownWarden(const std::string& wardenId);
    bool isKnownWarden(const std::string& wardenId) const;

    void setSimulateWriteFailure(bool shouldFail);
    void setSimulateMidCommitCrash(bool shouldCrash);
    void setSimulateBackupRestoreFailure(bool shouldFail);

    std::size_t totalNodes() const;
    std::size_t totalEdges() const;

    // Warden graph configuration operations
    bool addNode(const std::string& wardenId,
                 const std::string& name,
                 const std::string& type,
                 std::string& outNodeId,
                 std::string& errorMessage);

    bool updateNode(const std::string& wardenId,
                    const std::string& nodeId,
                    const std::string& newName,
                    const std::string& newType,
                    std::string& errorMessage);

    bool removeNode(const std::string& wardenId,
                    const std::string& nodeId,
                    const RoomManager* roomManager,
                    std::string& errorMessage);

    bool addEdge(const std::string& wardenId,
                 const std::string& fromNodeId,
                 const std::string& toNodeId,
                 long long distanceMetres,
                 std::string& errorMessage);

    bool updateEdge(const std::string& wardenId,
                    const std::string& fromNodeId,
                    const std::string& toNodeId,
                    long long newDistanceMetres,
                    std::string& errorMessage);

    bool removeEdge(const std::string& wardenId,
                    const std::string& fromNodeId,
                    const std::string& toNodeId,
                    std::string& errorMessage);

    // Queries & Shortest-Path Computation (Warden-only per PRD v2.0)
    bool getNode(const std::string& wardenId,
                 const std::string& nodeId,
                 CampusNode& outNode,
                 std::string& errorMessage) const;

    bool getAllNodes(const std::string& wardenId,
                     std::vector<CampusNode>& outNodes,
                     std::string& errorMessage) const;

    bool getAllEdges(const std::string& wardenId,
                     std::vector<CampusEdge>& outEdges,
                     std::string& errorMessage) const;

    // Read-only navigation queries (called through HostelBackend for authenticated Students and Wardens)
    bool getPublicNodes(std::vector<CampusNode>& outNodes, std::string& errorMessage) const;
    bool getPublicEdges(std::vector<CampusEdge>& outEdges, std::string& errorMessage) const;
    ShortestPathResult findPublicShortestRoute(const std::string& sourceNodeId,
                                               const std::string& destinationNodeId) const;

    bool findNodeByName(const std::string& name, CampusNode& outNode) const;
    bool hasNodeInternal(const std::string& nodeId) const;

    ShortestPathResult findShortestRoute(const std::string& wardenId,
                                         const std::string& sourceNodeId,
                                         const std::string& destinationNodeId) const;

    ShortestPathResult findRouteToBlock(const std::string& wardenId,
                                        const std::string& sourceNodeId,
                                        const std::string& blockId,
                                        const RoomManager& roomManager) const;
};

#endif
