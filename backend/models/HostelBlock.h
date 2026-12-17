#ifndef HOSTEL_BLOCK_H
#define HOSTEL_BLOCK_H

#include <cctype>
#include <iostream>
#include <string>

// Represents a hostel block (e.g., Block A, Block B).
// nodeId remains empty until Campus Graph / Route Optimization is implemented.
class HostelBlock {
private:
    std::string blockId;
    std::string name;
    std::string nodeId;
    bool active;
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
    HostelBlock() : active(false), valid(false) {}

    HostelBlock(const std::string& blockId,
                const std::string& name,
                const std::string& nodeId = "",
                bool active = true) {
        if (isBlank(blockId) || isBlank(name)) {
            this->blockId = "";
            this->name = "";
            this->nodeId = "";
            this->active = false;
            this->valid = false;
            return;
        }
        this->blockId = blockId;
        this->name = name;
        this->nodeId = nodeId;
        this->active = active;
        this->valid = true;
    }

    bool isValid() const { return valid; }
    std::string getBlockId() const { return blockId; }
    std::string getName() const { return name; }
    std::string getNodeId() const { return nodeId; }
    bool isActive() const { return active; }

    bool setName(const std::string& newName) {
        if (!valid || isBlank(newName)) {
            return false;
        }
        name = newName;
        return true;
    }

    void setActive(bool isActiveFlag) {
        if (valid) {
            active = isActiveFlag;
        }
    }

    void setNodeId(const std::string& newNodeId) {
        if (valid) {
            nodeId = newNodeId;
        }
    }

    void display() const {
        if (!valid) {
            std::cout << "Invalid hostel block record.\n";
            return;
        }
        std::cout << "Block ID : " << blockId
                  << " | Name: " << name
                  << " | Status: " << (active ? "Active" : "Inactive");
        if (!nodeId.empty()) {
            std::cout << " | Campus Node: " << nodeId;
        }
        std::cout << "\n";
    }
};

#endif
