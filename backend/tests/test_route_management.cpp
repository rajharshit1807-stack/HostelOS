#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>
#include "managers/RouteManager.h"
#include "managers/RoomManager.h"

namespace fs = std::filesystem;

static std::string readRaw(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    assert(in.is_open());
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static void writeRaw(const std::string& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    assert(out.is_open());
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.close();
}

int main() {
    const std::string testDir = "backend/tests/tmp_route_test_data";
    assert(testDir != "data" && testDir.find("tmp_") != std::string::npos);
    std::error_code ec;
    fs::remove_all(testDir, ec);

    std::string err;

    // 1. Empty graph, invalid operations, shortest paths, multiple paths & disconnected vertices
    {
        RoomManager roomMgr(testDir);
        RouteManager routeMgr(testDir);
        assert(roomMgr.initialize(err));
        assert(routeMgr.initialize(err));
        assert(routeMgr.totalNodes() == 0 && routeMgr.totalEdges() == 0);

        ShortestPathResult emptyRes = routeMgr.findShortestRoute("WRD-01", "NODE-101", "NODE-102");
        assert(!emptyRes.success && !emptyRes.reachable);

        // Reject unauthorized non-warden access
        std::vector<CampusNode> deniedNodes;
        assert(!routeMgr.getAllNodes("STU-101", deniedNodes, err));
        assert(!routeMgr.findShortestRoute("STU-101", "NODE-101", "NODE-102").success);
        std::string n1, n2, n3, n4, n5, badId;
        assert(!routeMgr.addNode("STU-101", "Gate", "Gate", badId, err));

        // Add valid fictional nodes & reject duplicates / invalid types
        assert(routeMgr.addNode("WRD-01", "Maintenance Office", "Maintenance", n1, err) && n1 == "NODE-101");
        assert(routeMgr.addNode("WRD-01", "Central Junction", "Junction", n2, err) && n2 == "NODE-102");
        assert(routeMgr.addNode("WRD-01", "Hostel Block A", "Hostel", n3, err) && n3 == "NODE-103");
        assert(routeMgr.addNode("WRD-01", "Library", "Library", n4, err) && n4 == "NODE-104");
        assert(routeMgr.addNode("WRD-01", "Isolated Annex", "Hostel", n5, err) && n5 == "NODE-105");
        assert(!routeMgr.addNode("WRD-01", "central junction", "Junction", badId, err));
        assert(!routeMgr.addNode("WRD-01", "Bad", "Airport", badId, err));

        // Add weighted undirected edges & reject invalid weights / self-loops / duplicates
        assert(!routeMgr.addEdge("WRD-01", n1, n1, 100, err));
        assert(!routeMgr.addEdge("WRD-01", n1, n2, 0, err));
        assert(!routeMgr.addEdge("WRD-01", n1, n2, -50, err));
        assert(!routeMgr.addEdge("WRD-01", n1, "NODE-999", 50, err));

        // Multiple paths n1 -> n3:
        // Direct edge n1-n3 = 400m; path via n2: n1-n2 (120m) + n2-n3 (130m) = 250m!
        assert(routeMgr.addEdge("WRD-01", n1, n3, 400, err));
        assert(!routeMgr.addEdge("WRD-01", n3, n1, 400, err)); // Reverse duplicate undirected edge rejected!
        assert(routeMgr.addEdge("WRD-01", n1, n2, 120, err));
        assert(routeMgr.addEdge("WRD-01", n2, n3, 130, err));
        assert(routeMgr.addEdge("WRD-01", n2, n4, 90, err));

        ShortestPathResult sp = routeMgr.findShortestRoute("WRD-01", n1, n3);
        assert(sp.success && sp.reachable && sp.totalDistanceMetres == 250);
        assert(sp.path.size() == 3);
        assert(sp.path[0].nodeId == n1 && sp.path[1].nodeId == n2 && sp.path[2].nodeId == n3);

        // Source == Destination
        ShortestPathResult same = routeMgr.findShortestRoute("WRD-01", n2, n2);
        assert(same.success && same.reachable && same.totalDistanceMetres == 0 && same.path.size() == 1);

        // Disconnected node
        ShortestPathResult disc = routeMgr.findShortestRoute("WRD-01", n1, n5);
        assert(disc.success && !disc.reachable);

        // Overflow-safe Dijkstra check: edges summing past LLONG_MAX do not wrap negative!
        const long long big = std::numeric_limits<long long>::max() - 10;
        std::string n6, n7;
        assert(routeMgr.addNode("WRD-01", "Far Gate", "Gate", n6, err));
        assert(routeMgr.addNode("WRD-01", "Outer Tower", "Junction", n7, err));
        assert(routeMgr.addEdge("WRD-01", n5, n6, big, err));
        assert(routeMgr.addEdge("WRD-01", n6, n7, 100, err));
        ShortestPathResult overflowSafe = routeMgr.findShortestRoute("WRD-01", n5, n7);
        assert(overflowSafe.success && !overflowSafe.reachable); // Path exceeds LLONG_MAX safely -> unreachable

        // Hostel block linking + routing to complaint block + node deletion protection
        std::string blkA;
        assert(roomMgr.createBlock("WRD-01", "Block A", blkA, err));
        assert(roomMgr.setBlockNodeId("WRD-01", blkA, n3, err));
        ShortestPathResult toBlk = routeMgr.findRouteToBlock("WRD-01", n1, blkA, roomMgr);
        assert(toBlk.success && toBlk.reachable && toBlk.totalDistanceMetres == 250);

        // Cannot remove n3 while linked to Block A
        assert(!routeMgr.removeNode("WRD-01", n3, &roomMgr, err));
        // Remove unlinked node n4 cleans incident edge cleanly
        assert(routeMgr.removeNode("WRD-01", n4, &roomMgr, err));
        assert(routeMgr.totalNodes() == 6);
        assert(!routeMgr.addEdge("WRD-01", n2, n4, 50, err));
    }

    // 2. Restart persistence & simulated crash recovery + sample campus graph check
    {
        RouteManager restarted(testDir);
        assert(restarted.initialize(err));
        assert(restarted.totalNodes() == 6);

        // Next nodeId must not collide after deletions
        std::string n8;
        assert(restarted.addNode("WRD-01", "Sports Ground", "Sports", n8, err));
        assert(n8 == "NODE-108");

        // Mid-commit crash recovery
        restarted.setSimulateMidCommitCrash(true);
        std::string crashed;
        assert(!restarted.addNode("WRD-01", "Should Rollback", "Gate", crashed, err));
        restarted.setSimulateMidCommitCrash(false);
        assert(fs::exists(testDir + "/.route_commit_journal"));

        RouteManager recovered(testDir);
        assert(recovered.initialize(err));
        assert(!fs::exists(testDir + "/.route_commit_journal"));
        CampusNode missing;
        assert(!recovered.findNodeByName("Should Rollback", missing));

        // Corrupt CSV rejected without overwriting
        std::string savedNodes = readRaw(testDir + "/campus_nodes.csv");
        writeRaw(testDir + "/campus_nodes.csv", "");
        RouteManager broken(testDir);
        assert(!broken.initialize(err));
        assert(readRaw(testDir + "/campus_nodes.csv").empty());
        writeRaw(testDir + "/campus_nodes.csv", savedNodes);
    }

    // 3. Validate samples/campus_nodes.csv and samples/campus_edges.csv
    {
        const std::string sDir = "backend/tests/tmp_sample_route";
        fs::remove_all(sDir, ec);
        fs::create_directories(sDir, ec);
        fs::copy_file("samples/campus_nodes.csv", sDir + "/campus_nodes.csv", fs::copy_options::overwrite_existing, ec);
        fs::copy_file("samples/campus_edges.csv", sDir + "/campus_edges.csv", fs::copy_options::overwrite_existing, ec);
        assert(!ec);

        RouteManager sampleRoute(sDir);
        assert(sampleRoute.initialize(err));
        assert(sampleRoute.totalNodes() == 11 && sampleRoute.totalEdges() == 15);
        ShortestPathResult sp = sampleRoute.findShortestRoute("WRD-01", "NODE-101", "NODE-109");
        assert(sp.success && sp.reachable && sp.totalDistanceMetres > 0);
        fs::remove_all(sDir, ec);
    }

    fs::remove_all(testDir, ec);
    std::cout << "ALL_ROUTE_MANAGEMENT_TESTS_PASSED\n";
    return 0;
}
