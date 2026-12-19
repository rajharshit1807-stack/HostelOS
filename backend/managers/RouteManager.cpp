#include "managers/RouteManager.h"

#include <cctype>

RouteManager::RouteManager(const std::string& dataDir)
    : normalizedNameToNodeId(32),
      repository(dataDir),
      nextNodeNum(101),
      initialized(false) {
    knownWardenIds.insert("WRD-01");
}

bool RouteManager::isBlank(const std::string& text) {
    for (char ch : text) {
        if (!std::isspace(static_cast<unsigned char>(ch))) {
            return false;
        }
    }
    return true;
}

std::string RouteManager::normalizeText(const std::string& text) {
    std::size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    std::string result;
    for (std::size_t i = start; i < end; ++i) {
        result += static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    }
    return result;
}

std::string RouteManager::generateNodeId() {
    std::string id;
    do {
        id = "NODE-" + std::to_string(nextNodeNum++);
    } while (graph.hasNode(id));
    return id;
}

bool RouteManager::rebuildIndex(std::string& errorMessage) {
    normalizedNameToNodeId.clear();
    const std::vector<CampusNode> allNodes = graph.getAllNodes();
    for (const CampusNode& n : allNodes) {
        const std::string key = normalizeText(n.getName());
        if (normalizedNameToNodeId.contains(key)) {
            errorMessage = "Duplicate campus node name '" + n.getName() + "'.";
            return false;
        }
        normalizedNameToNodeId.insert(key, n.getNodeId());
    }
    return true;
}

bool RouteManager::saveStateWithRollback(const std::vector<CampusNode>& prevNodes,
                                         const std::vector<CampusEdge>& prevEdges,
                                         int prevNextNodeNum,
                                         std::string& errorMessage) {
    const std::vector<CampusNode> curNodes = graph.getAllNodes();
    const std::vector<CampusEdge> curEdges = graph.getAllEdges();
    if (repository.saveAll(curNodes, curEdges, nextNodeNum, errorMessage)) {
        return true;
    }

    graph.clear();
    for (const CampusNode& n : prevNodes) {
        graph.addNode(n);
    }
    for (const CampusEdge& e : prevEdges) {
        graph.addEdge(e.getFromNodeId(), e.getToNodeId(), e.getDistanceMetres());
    }
    nextNodeNum = prevNextNodeNum;
    std::string rbErr;
    rebuildIndex(rbErr);
    return false;
}

bool RouteManager::initialize(std::string& errorMessage) {
    errorMessage.clear();
    std::vector<CampusNode> loadedNodes;
    std::vector<CampusEdge> loadedEdges;
    int loadedNext = 101;
    if (!repository.loadAll(loadedNodes, loadedEdges, loadedNext, errorMessage)) {
        initialized = false;
        return false;
    }

    CampusGraph newGraph;
    for (const CampusNode& n : loadedNodes) {
        if (!newGraph.addNode(n)) {
            errorMessage = "Duplicate or invalid campus node '" + n.getNodeId() + "'.";
            return false;
        }
    }
    for (const CampusEdge& e : loadedEdges) {
        if (!newGraph.addEdge(e.getFromNodeId(), e.getToNodeId(), e.getDistanceMetres())) {
            errorMessage = "Duplicate or invalid campus edge '" + e.getFromNodeId() +
                           " <-> " + e.getToNodeId() + "'.";
            return false;
        }
    }

    graph = newGraph;
    nextNodeNum = loadedNext;
    if (!rebuildIndex(errorMessage)) {
        initialized = false;
        return false;
    }

    initialized = true;
    return true;
}

bool RouteManager::isInitialized() const { return initialized; }

void RouteManager::registerKnownWarden(const std::string& wardenId) {
    if (!isBlank(wardenId)) {
        knownWardenIds.insert(wardenId);
    }
}

bool RouteManager::isKnownWarden(const std::string& wardenId) const {
    return knownWardenIds.count(wardenId) > 0;
}

void RouteManager::setSimulateWriteFailure(bool shouldFail) {
    repository.setSimulateWriteFailure(shouldFail);
}

void RouteManager::setSimulateMidCommitCrash(bool shouldCrash) {
    repository.setSimulateMidCommitCrash(shouldCrash);
}

void RouteManager::setSimulateBackupRestoreFailure(bool shouldFail) {
    repository.setSimulateBackupRestoreFailure(shouldFail);
}

std::size_t RouteManager::totalNodes() const { return graph.vertexCount(); }
std::size_t RouteManager::totalEdges() const { return graph.getAllEdges().size(); }

bool RouteManager::addNode(const std::string& wardenId,
                           const std::string& name,
                           const std::string& type,
                           std::string& outNodeId,
                           std::string& errorMessage) {
    outNodeId.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RouteManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    if (isBlank(name) || !CampusNode::isValidType(type)) {
        errorMessage = "Invalid campus location details (non-empty name and valid type required).";
        return false;
    }
    const std::string normName = normalizeText(name);
    if (normalizedNameToNodeId.contains(normName)) {
        errorMessage = "Campus location '" + name + "' already exists.";
        return false;
    }

    const std::vector<CampusNode> prevNodes = graph.getAllNodes();
    const std::vector<CampusEdge> prevEdges = graph.getAllEdges();
    const int prevNext = nextNodeNum;

    const std::string nodeId = generateNodeId();
    CampusNode node(nodeId, name, type);
    if (!node.isValid() || !graph.addNode(node)) {
        nextNodeNum = prevNext;
        errorMessage = "Failed to add campus node.";
        return false;
    }
    normalizedNameToNodeId.insert(normName, nodeId);

    if (!saveStateWithRollback(prevNodes, prevEdges, prevNext, errorMessage)) {
        return false;
    }
    outNodeId = nodeId;
    return true;
}

bool RouteManager::updateNode(const std::string& wardenId,
                              const std::string& nodeId,
                              const std::string& newName,
                              const std::string& newType,
                              std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RouteManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    CampusNode existing;
    if (!graph.getNode(nodeId, existing)) {
        errorMessage = "Campus node '" + nodeId + "' not found.";
        return false;
    }
    if (isBlank(newName) || !CampusNode::isValidType(newType)) {
        errorMessage = "Invalid campus location details.";
        return false;
    }
    const std::string normNew = normalizeText(newName);
    std::string existingOwner;
    if (normalizedNameToNodeId.find(normNew, existingOwner) && existingOwner != nodeId) {
        errorMessage = "Another campus location already uses name '" + newName + "'.";
        return false;
    }

    const std::vector<CampusNode> prevNodes = graph.getAllNodes();
    const std::vector<CampusEdge> prevEdges = graph.getAllEdges();
    const int prevNext = nextNodeNum;

    if (!graph.updateNode(nodeId, newName, newType)) {
        errorMessage = "Failed to update campus node '" + nodeId + "'.";
        return false;
    }
    rebuildIndex(errorMessage);
    return saveStateWithRollback(prevNodes, prevEdges, prevNext, errorMessage);
}

bool RouteManager::removeNode(const std::string& wardenId,
                              const std::string& nodeId,
                              const RoomManager* roomManager,
                              std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RouteManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    if (!graph.hasNode(nodeId)) {
        errorMessage = "Campus node '" + nodeId + "' not found.";
        return false;
    }
    if (roomManager != nullptr && roomManager->isInitialized()) {
        std::string linkedBlockId;
        if (roomManager->isCampusNodeInUse(nodeId, linkedBlockId)) {
            errorMessage = "Cannot remove campus node '" + nodeId +
                           "': it is linked to hostel block '" + linkedBlockId + "'.";
            return false;
        }
    }

    const std::vector<CampusNode> prevNodes = graph.getAllNodes();
    const std::vector<CampusEdge> prevEdges = graph.getAllEdges();
    const int prevNext = nextNodeNum;

    if (!graph.removeNode(nodeId)) {
        errorMessage = "Failed to remove campus node '" + nodeId + "'.";
        return false;
    }
    rebuildIndex(errorMessage);
    return saveStateWithRollback(prevNodes, prevEdges, prevNext, errorMessage);
}

bool RouteManager::addEdge(const std::string& wardenId,
                           const std::string& fromNodeId,
                           const std::string& toNodeId,
                           long long distanceMetres,
                           std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RouteManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    if (!graph.hasNode(fromNodeId) || !graph.hasNode(toNodeId)) {
        errorMessage = "Both source and destination campus nodes must exist.";
        return false;
    }
    if (fromNodeId == toNodeId) {
        errorMessage = "Self-loop campus connections are not allowed.";
        return false;
    }
    if (distanceMetres <= 0) {
        errorMessage = "Distance must be a positive integer (metres).";
        return false;
    }
    if (graph.hasEdge(fromNodeId, toNodeId)) {
        errorMessage = "Connection between '" + fromNodeId + "' and '" + toNodeId + "' already exists.";
        return false;
    }

    const std::vector<CampusNode> prevNodes = graph.getAllNodes();
    const std::vector<CampusEdge> prevEdges = graph.getAllEdges();
    const int prevNext = nextNodeNum;

    if (!graph.addEdge(fromNodeId, toNodeId, distanceMetres)) {
        errorMessage = "Failed to add campus connection.";
        return false;
    }
    return saveStateWithRollback(prevNodes, prevEdges, prevNext, errorMessage);
}

bool RouteManager::updateEdge(const std::string& wardenId,
                              const std::string& fromNodeId,
                              const std::string& toNodeId,
                              long long newDistanceMetres,
                              std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RouteManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    if (newDistanceMetres <= 0) {
        errorMessage = "Distance must be a positive integer (metres).";
        return false;
    }
    if (!graph.hasEdge(fromNodeId, toNodeId)) {
        errorMessage = "Connection between '" + fromNodeId + "' and '" + toNodeId + "' not found.";
        return false;
    }

    const std::vector<CampusNode> prevNodes = graph.getAllNodes();
    const std::vector<CampusEdge> prevEdges = graph.getAllEdges();
    const int prevNext = nextNodeNum;

    if (!graph.updateEdge(fromNodeId, toNodeId, newDistanceMetres)) {
        errorMessage = "Failed to update campus connection distance.";
        return false;
    }
    return saveStateWithRollback(prevNodes, prevEdges, prevNext, errorMessage);
}

bool RouteManager::removeEdge(const std::string& wardenId,
                              const std::string& fromNodeId,
                              const std::string& toNodeId,
                              std::string& errorMessage) {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RouteManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Unauthorized or unknown warden ID '" + wardenId + "'.";
        return false;
    }
    if (!graph.hasEdge(fromNodeId, toNodeId)) {
        errorMessage = "Connection between '" + fromNodeId + "' and '" + toNodeId + "' not found.";
        return false;
    }

    const std::vector<CampusNode> prevNodes = graph.getAllNodes();
    const std::vector<CampusEdge> prevEdges = graph.getAllEdges();
    const int prevNext = nextNodeNum;

    if (!graph.removeEdge(fromNodeId, toNodeId)) {
        errorMessage = "Failed to remove campus connection.";
        return false;
    }
    return saveStateWithRollback(prevNodes, prevEdges, prevNext, errorMessage);
}

bool RouteManager::getNode(const std::string& wardenId,
                           const std::string& nodeId,
                           CampusNode& outNode,
                           std::string& errorMessage) const {
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RouteManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Access denied: campus routing is restricted to authorized Wardens.";
        return false;
    }
    if (!graph.getNode(nodeId, outNode)) {
        errorMessage = "Campus node '" + nodeId + "' not found.";
        return false;
    }
    return true;
}

bool RouteManager::getAllNodes(const std::string& wardenId,
                               std::vector<CampusNode>& outNodes,
                               std::string& errorMessage) const {
    outNodes.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RouteManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Access denied: campus routing is restricted to authorized Wardens.";
        return false;
    }
    outNodes = graph.getAllNodes();
    return true;
}

bool RouteManager::getAllEdges(const std::string& wardenId,
                               std::vector<CampusEdge>& outEdges,
                               std::string& errorMessage) const {
    outEdges.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RouteManager is not initialized.";
        return false;
    }
    if (!isKnownWarden(wardenId)) {
        errorMessage = "Access denied: campus routing is restricted to authorized Wardens.";
        return false;
    }
    outEdges = graph.getAllEdges();
    return true;
}

bool RouteManager::getPublicNodes(std::vector<CampusNode>& outNodes,
                                  std::string& errorMessage) const {
    outNodes.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RouteManager is not initialized.";
        return false;
    }
    outNodes = graph.getAllNodes();
    return true;
}

bool RouteManager::getPublicEdges(std::vector<CampusEdge>& outEdges,
                                  std::string& errorMessage) const {
    outEdges.clear();
    errorMessage.clear();
    if (!initialized) {
        errorMessage = "RouteManager is not initialized.";
        return false;
    }
    outEdges = graph.getAllEdges();
    return true;
}

ShortestPathResult RouteManager::findPublicShortestRoute(const std::string& sourceNodeId,
                                                         const std::string& destinationNodeId) const {
    ShortestPathResult res;
    if (!initialized) {
        res.errorMessage = "RouteManager is not initialized.";
        return res;
    }
    return graph.shortestPath(sourceNodeId, destinationNodeId);
}

bool RouteManager::findNodeByName(const std::string& name, CampusNode& outNode) const {
    std::string nodeId;
    if (!normalizedNameToNodeId.find(normalizeText(name), nodeId)) {
        return false;
    }
    return graph.getNode(nodeId, outNode);
}

bool RouteManager::hasNodeInternal(const std::string& nodeId) const {
    return graph.hasNode(nodeId);
}

ShortestPathResult RouteManager::findShortestRoute(const std::string& wardenId,
                                                   const std::string& sourceNodeId,
                                                   const std::string& destinationNodeId) const {
    ShortestPathResult res;
    if (!initialized) {
        res.errorMessage = "RouteManager is not initialized.";
        return res;
    }
    if (!isKnownWarden(wardenId)) {
        res.errorMessage = "Access denied: campus routing is restricted to Wardens.";
        return res;
    }
    return graph.shortestPath(sourceNodeId, destinationNodeId);
}

ShortestPathResult RouteManager::findRouteToBlock(const std::string& wardenId,
                                                  const std::string& sourceNodeId,
                                                  const std::string& blockId,
                                                  const RoomManager& roomManager) const {
    ShortestPathResult res;
    if (!initialized) {
        res.errorMessage = "RouteManager is not initialized.";
        return res;
    }
    if (!isKnownWarden(wardenId)) {
        res.errorMessage = "Access denied: campus routing is restricted to Wardens.";
        return res;
    }
    if (!roomManager.isInitialized()) {
        res.errorMessage = "RoomManager is not initialized.";
        return res;
    }
    HostelBlock blk;
    if (!roomManager.findBlockById(blockId, blk)) {
        res.errorMessage = "Hostel block '" + blockId + "' not found.";
        return res;
    }
    if (isBlank(blk.getNodeId())) {
        res.errorMessage = "Hostel block '" + blk.getName() +
                           "' (" + blockId + ") is not linked to a campus graph node yet.";
        return res;
    }
    return graph.shortestPath(sourceNodeId, blk.getNodeId());
}
