#ifndef CAMPUS_NODE_H
#define CAMPUS_NODE_H

#include <cctype>
#include <iostream>
#include <string>
#include <vector>

// Represents a configurable campus vertex (hostel block, maintenance office, gate, junction, etc.).
class CampusNode {
private:
    std::string nodeId;
    std::string name;
    std::string type;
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
    static const std::vector<std::string>& validTypes() {
        static const std::vector<std::string> types = {
            "Hostel", "Maintenance", "Academic", "Library",
            "Mess", "Sports", "Medical", "Admin", "Gate", "Junction"
        };
        return types;
    }

    static bool isValidType(const std::string& t) {
        for (const auto& vt : validTypes()) {
            if (vt == t) return true;
        }
        return false;
    }

    CampusNode() : valid(false) {}

    CampusNode(const std::string& nodeId,
               const std::string& name,
               const std::string& type) {
        if (isBlank(nodeId) || isBlank(name) || !isValidType(type)) {
            this->valid = false;
            return;
        }
        this->nodeId = nodeId;
        this->name = name;
        this->type = type;
        this->valid = true;
    }

    bool isValid() const { return valid; }
    std::string getNodeId() const { return nodeId; }
    std::string getName() const { return name; }
    std::string getType() const { return type; }

    bool setName(const std::string& newName) {
        if (!valid || isBlank(newName)) {
            return false;
        }
        name = newName;
        return true;
    }

    bool setType(const std::string& newType) {
        if (!valid || !isValidType(newType)) {
            return false;
        }
        type = newType;
        return true;
    }

    void display() const {
        if (!valid) {
            std::cout << "Invalid campus node.\n";
            return;
        }
        std::cout << nodeId << " | " << name << " | Type: " << type << "\n";
    }
};

#endif
