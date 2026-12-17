#ifndef CAMPUS_EDGE_H
#define CAMPUS_EDGE_H

#include <cctype>
#include <iostream>
#include <string>

// Represents a weighted undirected connection between two campus locations (distance in positive metres).
// Endpoints are stored in canonical order (fromNodeId < toNodeId) to prevent undirected duplicates.
class CampusEdge {
private:
    std::string fromNodeId;
    std::string toNodeId;
    long long distanceMetres;
    bool valid;

    static bool isBlank(const std::string& text) {
        for (char ch : text) {
            if (!std::isspace(static_cast<unsigned char>(ch))) {
                return false;
            }
        }
        return true;
    }

public:
    static std::string makeCanonicalKey(const std::string& a, const std::string& b) {
        if (a <= b) {
            return a + "|" + b;
        }
        return b + "|" + a;
    }

    CampusEdge() : distanceMetres(0), valid(false) {}

    CampusEdge(const std::string& nodeA,
               const std::string& nodeB,
               long long distanceMetres)
        : distanceMetres(0), valid(false) {
        if (isBlank(nodeA) || isBlank(nodeB) || nodeA == nodeB || distanceMetres <= 0) {
            return;
        }
        if (nodeA <= nodeB) {
            this->fromNodeId = nodeA;
            this->toNodeId = nodeB;
        } else {
            this->fromNodeId = nodeB;
            this->toNodeId = nodeA;
        }
        this->distanceMetres = distanceMetres;
        this->valid = true;
    }

    bool isValid() const { return valid; }
    std::string getFromNodeId() const { return fromNodeId; }
    std::string getToNodeId() const { return toNodeId; }
    long long getDistanceMetres() const { return distanceMetres; }
    std::string getCanonicalKey() const { return makeCanonicalKey(fromNodeId, toNodeId); }

    bool connects(const std::string& nodeId) const {
        return valid && (fromNodeId == nodeId || toNodeId == nodeId);
    }

    bool setDistanceMetres(long long newDistance) {
        if (!valid || newDistance <= 0) {
            return false;
        }
        distanceMetres = newDistance;
        return true;
    }

    void display() const {
        if (!valid) {
            std::cout << "Invalid campus edge.\n";
            return;
        }
        std::cout << fromNodeId << " <-> " << toNodeId
                  << " (" << distanceMetres << " m)\n";
    }
};

#endif
