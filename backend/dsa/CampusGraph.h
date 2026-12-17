#ifndef CAMPUS_GRAPH_H
#define CAMPUS_GRAPH_H

#include <algorithm>
#include <limits>
#include <queue>
#include <string>
#include <utility>
#include <vector>
#include "dsa/ComplaintHashTable.h"
#include "models/CampusEdge.h"
#include "models/CampusNode.h"

struct RouteStep {
    std::string nodeId;
    std::string name;
    std::string type;
    long long cumulativeDistanceMetres = 0;
};

struct ShortestPathResult {
    bool success = false;
    bool reachable = false;
    std::string sourceNodeId;
    std::string destinationNodeId;
    long long totalDistanceMetres = 0;
    std::vector<RouteStep> path;
    std::string errorMessage;
};

/*
 * Weighted undirected graph backed by adjacency lists + separate-chaining hash index.
 * Uses Dijkstra's shortest-path algorithm with std::priority_queue min-heap and
 * overflow-safe long long distance accumulation.
 *
 * Complexities (V = vertices, E = undirected edges):
 * - addNode / hasNode: O(1) average via hash table
 * - addEdge / removeEdge: O(deg(u) + deg(v))
 * - removeNode: O(V + E) index compaction & incident edge cleanup
 * - shortestPath (Dijkstra): O((V + E) log V) time, O(V + E) space
 */
class CampusGraph {
private:
    struct Neighbor {
        std::size_t toIdx;
        long long weight;
    };

    std::vector<CampusNode> nodes;
    std::vector<std::vector<Neighbor>> adj;
    ComplaintHashTable<std::size_t> nodeIndex;

public:
    CampusGraph() : nodeIndex(32) {}

    void clear() {
        nodes.clear();
        adj.clear();
        nodeIndex.clear();
    }

    std::size_t vertexCount() const { return nodes.size(); }

    bool hasNode(const std::string& nodeId) const {
        return nodeIndex.contains(nodeId);
    }

    bool getNode(const std::string& nodeId, CampusNode& outNode) const {
        std::size_t idx = 0;
        if (!nodeIndex.find(nodeId, idx)) {
            return false;
        }
        outNode = nodes[idx];
        return true;
    }

    std::vector<CampusNode> getAllNodes() const {
        return nodes;
    }

    bool addNode(const CampusNode& node) {
        if (!node.isValid() || nodeIndex.contains(node.getNodeId())) {
            return false;
        }
        const std::size_t idx = nodes.size();
        nodes.push_back(node);
        adj.emplace_back();
        nodeIndex.insert(node.getNodeId(), idx);
        return true;
    }

    bool updateNode(const std::string& nodeId, const std::string& newName, const std::string& newType) {
        std::size_t idx = 0;
        if (!nodeIndex.find(nodeId, idx)) {
            return false;
        }
        CampusNode updated(nodeId, newName, newType);
        if (!updated.isValid()) {
            return false;
        }
        nodes[idx] = updated;
        return true;
    }

    bool hasEdge(const std::string& nodeA, const std::string& nodeB) const {
        std::size_t u = 0, v = 0;
        if (!nodeIndex.find(nodeA, u) || !nodeIndex.find(nodeB, v) || u == v) {
            return false;
        }
        for (const Neighbor& nb : adj[u]) {
            if (nb.toIdx == v) return true;
        }
        return false;
    }

    bool addEdge(const std::string& nodeA, const std::string& nodeB, long long distanceMetres) {
        if (distanceMetres <= 0) {
            return false;
        }
        std::size_t u = 0, v = 0;
        if (!nodeIndex.find(nodeA, u) || !nodeIndex.find(nodeB, v) || u == v) {
            return false;
        }
        for (const Neighbor& nb : adj[u]) {
            if (nb.toIdx == v) {
                return false; // Duplicate connection rejected
            }
        }
        adj[u].push_back({v, distanceMetres});
        adj[v].push_back({u, distanceMetres});
        return true;
    }

    bool updateEdge(const std::string& nodeA, const std::string& nodeB, long long newDistance) {
        if (newDistance <= 0) {
            return false;
        }
        std::size_t u = 0, v = 0;
        if (!nodeIndex.find(nodeA, u) || !nodeIndex.find(nodeB, v) || u == v) {
            return false;
        }
        bool updatedU = false, updatedV = false;
        for (Neighbor& nb : adj[u]) {
            if (nb.toIdx == v) {
                nb.weight = newDistance;
                updatedU = true;
                break;
            }
        }
        for (Neighbor& nb : adj[v]) {
            if (nb.toIdx == u) {
                nb.weight = newDistance;
                updatedV = true;
                break;
            }
        }
        return updatedU && updatedV;
    }

    bool removeEdge(const std::string& nodeA, const std::string& nodeB) {
        std::size_t u = 0, v = 0;
        if (!nodeIndex.find(nodeA, u) || !nodeIndex.find(nodeB, v) || u == v) {
            return false;
        }
        auto eraseTarget = [](std::vector<Neighbor>& list, std::size_t target) -> bool {
            for (std::size_t i = 0; i < list.size(); ++i) {
                if (list[i].toIdx == target) {
                    list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            return false;
        };
        const bool r1 = eraseTarget(adj[u], v);
        const bool r2 = eraseTarget(adj[v], u);
        return r1 && r2;
    }

    bool removeNode(const std::string& nodeId) {
        std::size_t target = 0;
        if (!nodeIndex.find(nodeId, target)) {
            return false;
        }

        // Snapshot edges without incident edges to target, then rebuild cleanly to keep indices compact
        std::vector<CampusNode> keptNodes;
        keptNodes.reserve(nodes.size() - 1);
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (i != target) {
                keptNodes.push_back(nodes[i]);
            }
        }
        const std::vector<CampusEdge> keptEdges = getAllEdgesExcluding(nodeId);

        clear();
        for (const CampusNode& n : keptNodes) {
            addNode(n);
        }
        for (const CampusEdge& e : keptEdges) {
            addEdge(e.getFromNodeId(), e.getToNodeId(), e.getDistanceMetres());
        }
        return true;
    }

    std::vector<CampusEdge> getAllEdges() const {
        return getAllEdgesExcluding("");
    }

    ShortestPathResult shortestPath(const std::string& sourceNodeId,
                                    const std::string& destinationNodeId) const {
        ShortestPathResult result;
        result.sourceNodeId = sourceNodeId;
        result.destinationNodeId = destinationNodeId;

        if (nodes.empty()) {
            result.errorMessage = "Campus graph is empty.";
            return result;
        }

        std::size_t src = 0, dst = 0;
        if (!nodeIndex.find(sourceNodeId, src)) {
            result.errorMessage = "Source campus location '" + sourceNodeId + "' not found.";
            return result;
        }
        if (!nodeIndex.find(destinationNodeId, dst)) {
            result.errorMessage = "Destination campus location '" + destinationNodeId + "' not found.";
            return result;
        }

        if (src == dst) {
            result.success = true;
            result.reachable = true;
            result.totalDistanceMetres = 0;
            result.path.push_back({nodes[src].getNodeId(), nodes[src].getName(), nodes[src].getType(), 0});
            return result;
        }

        const long long INF = std::numeric_limits<long long>::max();
        const std::size_t n = nodes.size();
        std::vector<long long> dist(n, INF);
        std::vector<std::size_t> parent(n, n);
        std::vector<bool> visited(n, false);

        struct HeapState {
            long long d;
            std::size_t u;
            std::string nodeId;
            bool operator>(const HeapState& other) const {
                if (d != other.d) return d > other.d;
                return nodeId > other.nodeId;
            }
        };

        std::priority_queue<HeapState, std::vector<HeapState>, std::greater<HeapState>> pq;
        dist[src] = 0;
        pq.push({0, src, nodes[src].getNodeId()});

        while (!pq.empty()) {
            HeapState cur = pq.top();
            pq.pop();

            if (visited[cur.u] || cur.d > dist[cur.u]) {
                continue;
            }
            visited[cur.u] = true;
            if (cur.u == dst) {
                break;
            }

            for (const Neighbor& nb : adj[cur.u]) {
                if (visited[nb.toIdx] || nb.weight <= 0) {
                    continue;
                }
                // Overflow-safe addition check before computing cur.d + nb.weight
                if (dist[cur.u] > INF - nb.weight) {
                    continue;
                }
                const long long cand = dist[cur.u] + nb.weight;
                if (cand < dist[nb.toIdx] ||
                    (cand == dist[nb.toIdx] && parent[nb.toIdx] < n &&
                     nodes[cur.u].getNodeId() < nodes[parent[nb.toIdx]].getNodeId())) {
                    dist[nb.toIdx] = cand;
                    parent[nb.toIdx] = cur.u;
                    pq.push({cand, nb.toIdx, nodes[nb.toIdx].getNodeId()});
                }
            }
        }

        result.success = true;
        if (dist[dst] == INF) {
            result.reachable = false;
            result.errorMessage = "No route exists between '" + sourceNodeId +
                                  "' and '" + destinationNodeId + "'.";
            return result;
        }

        std::vector<std::size_t> revPath;
        for (std::size_t cur = dst; cur != n; cur = parent[cur]) {
            revPath.push_back(cur);
            if (cur == src) break;
        }
        std::reverse(revPath.begin(), revPath.end());

        result.reachable = true;
        result.totalDistanceMetres = dist[dst];
        result.path.reserve(revPath.size());
        for (std::size_t v : revPath) {
            result.path.push_back({nodes[v].getNodeId(), nodes[v].getName(), nodes[v].getType(), dist[v]});
        }
        return result;
    }

private:
    std::vector<CampusEdge> getAllEdgesExcluding(const std::string& excludeNodeId) const {
        std::vector<CampusEdge> edges;
        for (std::size_t u = 0; u < nodes.size(); ++u) {
            const std::string& idU = nodes[u].getNodeId();
            if (!excludeNodeId.empty() && idU == excludeNodeId) continue;
            for (const Neighbor& nb : adj[u]) {
                if (u < nb.toIdx) {
                    const std::string& idV = nodes[nb.toIdx].getNodeId();
                    if (!excludeNodeId.empty() && idV == excludeNodeId) continue;
                    CampusEdge edge(idU, idV, nb.weight);
                    if (edge.isValid()) {
                        edges.push_back(edge);
                    }
                }
            }
        }
        return edges;
    }
};

#endif
