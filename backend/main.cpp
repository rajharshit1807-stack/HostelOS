#include <cctype>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include "managers/HostelBackend.h"
#include "storage/CsvUtils.h"
#include "utils/ConsolePassword.h"
#include "utils/DisplayFormat.h"

using namespace std;

namespace {

string trimWhitespace(const string& text) {
    size_t start = 0;
    while (start < text.size() && isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    size_t end = text.size();
    while (end > start && isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(start, end - start);
}

bool readLineSafe(string& outLine, bool& reachedEof) {
    if (!getline(cin, outLine)) {
        reachedEof = true;
        return false;
    }
    outLine = trimWhitespace(outLine);
    return true;
}

bool readPasswordSafe(string& outPassword, bool& reachedEof) {
    if (!ConsolePassword::readPassword(outPassword)) {
        reachedEof = true;
        return false;
    }
    return true;
}

bool readMenuChoice(int minChoice, int maxChoice, int& outChoice, bool& reachedEof) {
    string trimmed;
    if (!readLineSafe(trimmed, reachedEof)) {
        return false;
    }
    if (trimmed.empty()) {
        return false;
    }
    long long val = 0;
    for (char ch : trimmed) {
        if (!isdigit(static_cast<unsigned char>(ch))) {
            return false;
        }
        val = val * 10 + (ch - '0');
        if (val > 1000000LL) {
            return false;
        }
    }
    if (val < minChoice || val > maxChoice) {
        return false;
    }
    outChoice = static_cast<int>(val);
    return true;
}

bool readPositiveLongLong(long long& outVal, bool& reachedEof) {
    string trimmed;
    if (!readLineSafe(trimmed, reachedEof) || trimmed.empty()) {
        return false;
    }
    long long val = 0;
    for (char ch : trimmed) {
        if (!isdigit(static_cast<unsigned char>(ch))) {
            return false;
        }
        val = val * 10 + (ch - '0');
        if (val > 1000000000LL) {
            return false;
        }
    }
    if (val <= 0) return false;
    outVal = val;
    return true;
}

bool readLocalDateTimeUtc(const string& prompt,
                          int tzOffsetMinutes,
                          time_t& outUtc,
                          bool& reachedEof) {
    cout << prompt << " (YYYY-MM-DD HH:MM, Asia/Kolkata): ";
    string raw;
    if (!readLineSafe(raw, reachedEof)) {
        return false;
    }
    if (raw.size() != 16 || raw[10] != ' ') {
        cout << "Invalid format. Expected YYYY-MM-DD HH:MM (e.g., 2026-12-20 08:30).\n";
        return false;
    }
    string datePart = raw.substr(0, 10);
    string timePart = raw.substr(11, 5);
    int hour = 0, minute = 0;
    if (!CsvUtils::isValidDateString(datePart) ||
        !CsvUtils::parseTimeHHMM(timePart, hour, minute)) {
        cout << "Invalid date or time value.\n";
        return false;
    }
    if (!CsvUtils::localDateTimeToUtc(datePart, 0, hour, minute, tzOffsetMinutes * 60, outUtc)) {
        cout << "Failed to convert timestamp.\n";
        return false;
    }
    return true;
}

string formatDuration(long long seconds) {
    if (seconds < 0) return "N/A";
    long long hours = seconds / 3600;
    long long mins = (seconds % 3600) / 60;
    long long secs = seconds % 60;
    return to_string(hours) + "h " + to_string(mins) + "m " + to_string(secs) + "s";
}

string formatPercentOrNa(bool hasValue, double val) {
    if (!hasValue) return "N/A";
    ostringstream oss;
    oss << fixed << setprecision(2) << val << "%";
    return oss.str();
}

void printComplaintDetailed(const Complaint& c, time_t now) {
    c.displayComplaint(now);
    if (c.isEscalated(now)) {
        cout << "Overdue Duration : " << formatDuration(c.getOverdueSeconds(now)) << "\n";
    }
    if (c.getStatus() == "Resolved") {
        cout << "Resolution Time  : " << formatDuration(c.getResolutionDurationSeconds()) << "\n";
        cout << "Deadline Met?    : " << (c.wasDeadlineMissed() ? "No (Missed)" : "Yes (On Time)") << "\n";
    }
}

void printComplaintList(const vector<Complaint>& list, time_t now) {
    if (list.empty()) {
        cout << "No complaints found.\n";
        return;
    }
    for (const Complaint& c : list) {
        cout << "------------------------------------------------------\n";
        printComplaintDetailed(c, now);
    }
    cout << "------------------------------------------------------\n";
}

void printShortestRoute(const ShortestPathResult& route) {
    if (!route.success) {
        cout << "Route lookup error: " << route.errorMessage << "\n";
        return;
    }
    if (!route.reachable) {
        cout << "No route available: " << route.errorMessage << "\n";
        return;
    }
    cout << "\n--- Shortest Campus Route (Total: " << route.totalDistanceMetres << " m) ---\n";
    for (size_t i = 0; i < route.path.size(); ++i) {
        cout << "  " << (i + 1) << ". [" << route.path[i].nodeId << "] "
             << route.path[i].name << " (" << route.path[i].type
             << ") - cumulative: " << route.path[i].cumulativeDistanceMetres << " m\n";
    }
}

bool selectCategoryAndIssue(string& outCategory, string& outIssue, bool& reachedEof) {
    cout << "\nSelect Complaint Category:\n"
         << "1. Electrical\n2. Plumbing\n3. Furniture\n4. Cleaning\nEnter category (1-4): ";
    int catChoice = 0;
    if (!readMenuChoice(1, 4, catChoice, reachedEof)) {
        return false;
    }

    vector<string> issues;
    if (catChoice == 1) {
        outCategory = "Electrical";
        issues = {"Short circuit", "Exposed live wire", "Complete room power failure", "Faulty tubelight", "Other"};
    } else if (catChoice == 2) {
        outCategory = "Plumbing";
        issues = {"Severe flooding", "Water supply unavailable", "Overflowing toilet", "Leaking tap", "Other"};
    } else if (catChoice == 3) {
        outCategory = "Furniture";
        issues = {
            "Broken bed",
            "Unsafe or unstable bed",
            "Collapsed bed",
            "Damaged mattress",
            "Broken study table",
            "Broken chair",
            "Broken room door",
            "Damaged door handle",
            "Faulty door lock",
            "Broken cupboard or wardrobe",
            "Damaged cupboard lock",
            "Broken drawer",
            "Jammed drawer",
            "Loose drawer handle",
            "Damaged shelves",
            "Broken cupboard hinges",
            "Termite infestation in furniture",
            "Other"
        };
    } else {
        outCategory = "Cleaning";
        issues = {
            "Dirty bathroom",
            "Unpleasant odour",
            "Pest or insect infestation",
            "Unclean common area",
            "Overflowing dustbin",
            "Garbage not collected",
            "Routine room cleaning",
            "Other"
        };
    }

    cout << "\nSelect Specific Issue:\n";
    for (size_t i = 0; i < issues.size(); ++i) {
        cout << (i + 1) << ". " << issues[i] << "\n";
    }
    cout << "Enter issue (1-" << issues.size() << "): ";
    int issueChoice = 0;
    if (!readMenuChoice(1, static_cast<int>(issues.size()), issueChoice, reachedEof)) {
        return false;
    }

    if (issues[static_cast<size_t>(issueChoice - 1)] == "Other") {
        cout << "Enter specific issue title (provisional P3 for warden review): ";
        string customIssue;
        if (!readLineSafe(customIssue, reachedEof) || customIssue.empty()) {
            return false;
        }
        outIssue = customIssue;
    } else {
        outIssue = issues[static_cast<size_t>(issueChoice - 1)];
    }
    return true;
}

void runProfileMenu(HostelBackend& backend, const string& token, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- My Profile ---\n"
             << "1. View profile\n2. Update name\n3. Change password\n4. Back\nEnter choice (1-4): ";
        int ch = 0;
        if (!readMenuChoice(1, 4, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }
        if (ch == 1) {
            PublicUserView u;
            StudentProfile s;
            bool hasStu = false;
            BackendStatus st = backend.getOwnProfile(token, u, s, hasStu);
            if (!st.ok) {
                cout << "Failed: " << st.message << "\n";
                continue;
            }
            u.display();
            if (hasStu) s.display();
        } else if (ch == 2) {
            string newName;
            cout << "Enter updated full name: ";
            if (!readLineSafe(newName, reachedEof)) return;
            BackendStatus st = backend.updateOwnName(token, newName);
            cout << (st.ok ? "Name updated successfully.\n" : ("Failed: " + st.message + "\n"));
        } else if (ch == 3) {
            string curPass, newPass;
            cout << "Enter current password: ";
            if (!readPasswordSafe(curPass, reachedEof)) return;
            cout << "Enter new password (min 8 chars): ";
            if (!readPasswordSafe(newPass, reachedEof)) return;
            BackendStatus st = backend.changePassword(token, curPass, newPass);
            cout << (st.ok ? "Password updated successfully.\n" : ("Failed: " + st.message + "\n"));
        } else {
            inMenu = false;
        }
    }
}

void runStudentRoomSubmenu(HostelBackend& backend, const string& token, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Student Room Portal ---\n"
             << "1. View my room & allocation history\n"
             << "2. Browse available rooms (privacy-safe)\n"
             << "3. Submit room transfer request\n"
             << "4. View my transfer history\n"
             << "5. Back\nEnter choice (1-5): ";
        int ch = 0;
        if (!readMenuChoice(1, 5, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }
        if (ch == 1) {
            bool hasRoom = false;
            string disp, rId;
            backend.getOwnActiveRoomDisplay(token, hasRoom, disp, rId);
            cout << "Current Room: " << (hasRoom ? (disp + " (" + rId + ")") : "Unallocated") << "\n";
            vector<RoomAllocation> allocs;
            vector<RoomTransferRequest> trfs;
            BackendStatus st = backend.getOwnRoomHistory(token, allocs, trfs);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            for (const auto& a : allocs) a.display();
        } else if (ch == 2) {
            vector<RoomAvailabilityView> rms;
            BackendStatus st = backend.getPublicRooms(token, false, "", "", 0, rms);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            if (rms.empty()) cout << "No active rooms configured yet.\n";
            for (const auto& r : rms) r.display();
        } else if (ch == 3) {
            string toRmId, reason, trfId;
            cout << "Enter target Room ID (e.g., RM-1002): ";
            if (!readLineSafe(toRmId, reachedEof)) return;
            cout << "Enter reason for transfer: ";
            if (!readLineSafe(reason, reachedEof)) return;
            BackendStatus st = backend.requestRoomTransfer(token, toRmId, reason, trfId);
            cout << (st.ok ? ("Transfer submitted: " + trfId + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 4) {
            vector<RoomAllocation> allocs;
            vector<RoomTransferRequest> trfs;
            BackendStatus st = backend.getOwnRoomHistory(token, allocs, trfs);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            if (trfs.empty()) cout << "No transfer requests.\n";
            for (const auto& t : trfs) t.display();
        } else {
            inMenu = false;
        }
    }
}

void runStudentMessSubmenu(HostelBackend& backend, const string& token, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Student Mess Management ---\n"
             << "1. View weekly menu & deadlines\n2. Opt out of a meal\n3. Cancel meal opt-out\n"
             << "4. View my meal preferences\n5. Back\nEnter choice (1-5): ";
        int ch = 0;
        if (!readMenuChoice(1, 5, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }
        if (ch == 1) {
            string dayFilter;
            cout << "Weekday filter (blank for all): ";
            if (!readLineSafe(dayFilter, reachedEof)) return;
            vector<MessMenuEntry> menu;
            vector<MealDeadline> dls;
            BackendStatus st = backend.getWeeklyMenu(token, dayFilter, menu, dls);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            for (const auto& e : menu) e.display();
            cout << "\n--- Deadlines (Asia/Kolkata UTC+05:30) ---\n";
            for (const auto& d : dls) d.display();
        } else if (ch == 2 || ch == 3) {
            string mealDate, meal;
            cout << "Enter meal date (YYYY-MM-DD): ";
            if (!readLineSafe(mealDate, reachedEof)) return;
            cout << "Enter meal (Breakfast / Lunch / Dinner): ";
            if (!readLineSafe(meal, reachedEof)) return;
            BackendStatus st = (ch == 2)
                ? backend.optOutMeal(token, mealDate, meal)
                : backend.cancelMealOptOut(token, mealDate, meal);
            cout << (st.ok ? (st.message + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 4) {
            vector<MealPreference> prefs;
            BackendStatus st = backend.getOwnMealPreferences(token, prefs);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            if (prefs.empty()) cout << "No meal preferences recorded.\n";
            for (const auto& p : prefs) {
                cout << DisplayFormat::formatIsoDateToDisplay(p.getMealDate()) << " | " << p.getMeal()
                     << " | " << (p.isAttending() ? "Attending" : "Opted Out") << "\n";
            }
        } else {
            inMenu = false;
        }
    }
}

void runStudentLeaveSubmenu(HostelBackend& backend, const string& token, bool& reachedEof) {
    const int tzMins = backend.getMessTimezoneOffsetMinutes();
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Student Leave Management ---\n"
             << "1. Submit leave application\n2. Edit pending leave\n3. Cancel pending leave\n"
             << "4. View my leaves\n5. Back\nEnter choice (1-5): ";
        int ch = 0;
        if (!readMenuChoice(1, 5, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }
        if (ch == 1) {
            time_t depAt = 0, retAt = 0;
            if (!readLocalDateTimeUtc("Enter departure", tzMins, depAt, reachedEof)) {
                if (reachedEof) return;
                continue;
            }
            if (!readLocalDateTimeUtc("Enter expected return", tzMins, retAt, reachedEof)) {
                if (reachedEof) return;
                continue;
            }
            string reason, leaveId;
            cout << "Enter leave reason: ";
            if (!readLineSafe(reason, reachedEof)) return;
            BackendStatus st = backend.submitLeave(token, depAt, retAt, reason, leaveId);
            cout << (st.ok ? ("Submitted: " + leaveId + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 2) {
            string leaveId, reason;
            cout << "Enter Pending Leave ID (e.g., LV-1001): ";
            if (!readLineSafe(leaveId, reachedEof)) return;
            time_t depAt = 0, retAt = 0;
            if (!readLocalDateTimeUtc("Enter new departure", tzMins, depAt, reachedEof)) {
                if (reachedEof) return;
                continue;
            }
            if (!readLocalDateTimeUtc("Enter new return", tzMins, retAt, reachedEof)) {
                if (reachedEof) return;
                continue;
            }
            cout << "Enter updated reason: ";
            if (!readLineSafe(reason, reachedEof)) return;
            BackendStatus st = backend.editPendingLeave(token, leaveId, depAt, retAt, reason);
            cout << (st.ok ? "Leave updated.\n" : ("Failed: " + st.message + "\n"));
        } else if (ch == 3) {
            string leaveId;
            cout << "Enter Pending Leave ID to cancel: ";
            if (!readLineSafe(leaveId, reachedEof)) return;
            BackendStatus st = backend.cancelLeave(token, leaveId);
            cout << (st.ok ? "Leave cancelled.\n" : ("Failed: " + st.message + "\n"));
        } else if (ch == 4) {
            vector<LeaveRequest> leaves;
            BackendStatus st = backend.getOwnLeaves(token, leaves);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            if (leaves.empty()) cout << "No leave requests.\n";
            for (const auto& l : leaves) l.display();
        } else {
            inMenu = false;
        }
    }
}

void runStudentPortal(HostelBackend& backend, AuthSession& session, bool& reachedEof) {
    bool inPortal = true;
    while (inPortal) {
        bool hasRoom = false;
        string roomDisp, roomId;
        backend.getOwnActiveRoomDisplay(session.token, hasRoom, roomDisp, roomId);

        cout << "\n=== Student Menu (" << session.name << " | " << session.studentId
             << " | Room: " << (hasRoom ? roomDisp : "Unallocated") << ") ===\n"
             << "1. Profile & Password\n"
             << "2. Register Complaint\n"
             << "3. View & Track My Complaints\n"
             << "4. Room Information & Transfers\n"
             << "5. Mess Preferences\n"
             << "6. Leave Requests\n"
             << "7. Logout\nEnter choice (1-7): ";

        int ch = 0;
        if (!readMenuChoice(1, 7, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }

        if (ch == 1) {
            runProfileMenu(backend, session.token, reachedEof);
            if (reachedEof) return;
        } else if (ch == 2) {
            string cat, issue, desc, cmpId;
            if (!selectCategoryAndIssue(cat, issue, reachedEof)) {
                if (reachedEof) return;
                cout << "Cancelled / invalid category or issue.\n";
                continue;
            }
            cout << "Enter complaint description: ";
            if (!readLineSafe(desc, reachedEof)) return;
            BackendStatus st = backend.submitComplaint(session.token, cat, issue, desc, cmpId);
            cout << (st.ok ? ("Complaint registered: " + cmpId + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 3) {
            cout << "Enter Complaint ID (blank to list all yours): ";
            string cmpId;
            if (!readLineSafe(cmpId, reachedEof)) return;
            if (cmpId.empty()) {
                vector<Complaint> list;
                BackendStatus st = backend.getOwnComplaints(session.token, list);
                if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
                printComplaintList(list, time(nullptr));
            } else {
                Complaint c;
                vector<ComplaintEvent> hist;
                BackendStatus st = backend.findOwnComplaint(session.token, cmpId, c, hist);
                if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
                printComplaintDetailed(c, time(nullptr));
                cout << "\n--- History ---\n";
                for (const auto& ev : hist) ev.display();
            }
        } else if (ch == 4) {
            runStudentRoomSubmenu(backend, session.token, reachedEof);
            if (reachedEof) return;
        } else if (ch == 5) {
            runStudentMessSubmenu(backend, session.token, reachedEof);
            if (reachedEof) return;
        } else if (ch == 6) {
            runStudentLeaveSubmenu(backend, session.token, reachedEof);
            if (reachedEof) return;
        } else if (ch == 7) {
            backend.logout(session.token);
            cout << "Logged out.\n";
            inPortal = false;
        }
    }
}

void runWardenStudentAdminSubmenu(HostelBackend& backend, const string& token, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Warden Student & Account Management ---\n"
             << "1. Review pending student registrations\n"
             << "2. View all students & users\n"
             << "3. Activate / Deactivate a user account\n"
             << "4. Create additional Warden account\n"
             << "5. Back\nEnter choice (1-5): ";
        int ch = 0;
        if (!readMenuChoice(1, 5, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }
        if (ch == 1) {
            vector<StudentProfile> pending;
            BackendStatus st = backend.getPendingStudents(token, pending);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            if (pending.empty()) {
                cout << "No pending student registrations.\n";
                continue;
            }
            for (const auto& s : pending) s.display();
            string stuId, dec, roomId, allocId;
            cout << "Enter Student ID to review (blank to cancel): ";
            if (!readLineSafe(stuId, reachedEof)) return;
            if (stuId.empty()) continue;
            cout << "Approve (a) or Reject (r)?: ";
            if (!readLineSafe(dec, reachedEof)) return;
            if (dec.empty() || (dec[0] != 'a' && dec[0] != 'A' && dec[0] != 'r' && dec[0] != 'R')) {
                cout << "Invalid choice.\n";
                continue;
            }
            bool approve = (dec[0] == 'a' || dec[0] == 'A');
            if (approve) {
                cout << "Optional Room ID to allocate immediately (blank for unallocated): ";
                if (!readLineSafe(roomId, reachedEof)) return;
            }
            BackendStatus rev = backend.reviewStudentRegistration(token, stuId, approve, roomId, allocId);
            if (rev.ok) {
                cout << rev.message << (allocId.empty() ? "" : (" Allocation: " + allocId)) << "\n";
            } else {
                cout << "Failed: " << rev.message << "\n";
            }
        } else if (ch == 2) {
            vector<PublicUserView> users;
            vector<StudentProfile> stus;
            backend.getAllUsers(token, users);
            backend.getAllStudents(token, stus);
            cout << "\n--- Users ---\n";
            for (const auto& u : users) u.display();
            cout << "\n--- Student Profiles ---\n";
            for (const auto& s : stus) s.display();
        } else if (ch == 3) {
            string uid, actIn;
            cout << "Enter User ID (e.g., USR-101): ";
            if (!readLineSafe(uid, reachedEof)) return;
            cout << "Activate (a) or Deactivate (d)?: ";
            if (!readLineSafe(actIn, reachedEof)) return;
            bool makeActive = (!actIn.empty() && (actIn[0] == 'a' || actIn[0] == 'A'));
            BackendStatus st = backend.setUserActive(token, uid, makeActive);
            cout << (st.ok ? (st.message + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 4) {
            string name, pass, newWrd;
            cout << "Enter new Warden name: ";
            if (!readLineSafe(name, reachedEof)) return;
            cout << "Enter password (min 8 chars): ";
            if (!readPasswordSafe(pass, reachedEof)) return;
            BackendStatus st = backend.createWarden(token, name, pass, newWrd);
            cout << (st.ok ? ("Created Warden: " + newWrd + "\n") : ("Failed: " + st.message + "\n"));
        } else {
            inMenu = false;
        }
    }
}

void runWardenCampusMenu(HostelBackend& backend, const string& token, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Warden Campus Graph & Route Optimization ---\n"
             << "1. View all campus locations & connections\n"
             << "2. Add campus location (node)\n"
             << "3. Remove campus location (node)\n"
             << "4. Add or update connection (weighted edge)\n"
             << "5. Remove connection\n"
             << "6. Link Hostel Block to campus location\n"
             << "7. Shortest route between two locations (Dijkstra)\n"
             << "8. Shortest route from source to a Complaint's hostel block\n"
             << "9. Back\nEnter choice (1-9): ";
        int ch = 0;
        if (!readMenuChoice(1, 9, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }
        if (ch == 1) {
            vector<CampusNode> nodes;
            vector<CampusEdge> edges;
            BackendStatus st = backend.getCampusGraph(token, nodes, edges);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            cout << "\n--- Campus Locations ---\n";
            if (nodes.empty()) cout << "No nodes configured.\n";
            for (const auto& n : nodes) n.display();
            cout << "\n--- Connections ---\n";
            if (edges.empty()) cout << "No edges configured.\n";
            for (const auto& e : edges) e.display();
        } else if (ch == 2) {
            string name, type, nodeId;
            cout << "Enter location name: ";
            if (!readLineSafe(name, reachedEof)) return;
            cout << "Enter type (Hostel/Maintenance/Academic/Library/Mess/Sports/Medical/Admin/Gate/Junction): ";
            if (!readLineSafe(type, reachedEof)) return;
            BackendStatus st = backend.addCampusNode(token, name, type, nodeId);
            cout << (st.ok ? ("Added campus node: " + nodeId + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 3) {
            string nodeId;
            cout << "Enter Node ID to remove: ";
            if (!readLineSafe(nodeId, reachedEof)) return;
            BackendStatus st = backend.removeCampusNode(token, nodeId);
            cout << (st.ok ? (st.message + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 4) {
            string a, b, upd;
            long long dist = 0;
            cout << "From Node ID: ";
            if (!readLineSafe(a, reachedEof)) return;
            cout << "To Node ID: ";
            if (!readLineSafe(b, reachedEof)) return;
            cout << "Distance in metres (> 0): ";
            if (!readPositiveLongLong(dist, reachedEof)) {
                if (reachedEof) return;
                cout << "Invalid distance.\n";
                continue;
            }
            cout << "Update existing edge? (y/n): ";
            if (!readLineSafe(upd, reachedEof)) return;
            bool isUpd = (!upd.empty() && (upd[0] == 'y' || upd[0] == 'Y'));
            BackendStatus st = isUpd
                ? backend.updateCampusEdge(token, a, b, dist)
                : backend.addCampusEdge(token, a, b, dist);
            cout << (st.ok ? (st.message + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 5) {
            string a, b;
            cout << "From Node ID: ";
            if (!readLineSafe(a, reachedEof)) return;
            cout << "To Node ID: ";
            if (!readLineSafe(b, reachedEof)) return;
            BackendStatus st = backend.removeCampusEdge(token, a, b);
            cout << (st.ok ? (st.message + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 6) {
            string blkId, nodeId;
            cout << "Enter Hostel Block ID (e.g., BLK-101): ";
            if (!readLineSafe(blkId, reachedEof)) return;
            cout << "Enter Campus Node ID (or blank to unlink): ";
            if (!readLineSafe(nodeId, reachedEof)) return;
            BackendStatus st = backend.linkBlockToCampusNode(token, blkId, nodeId);
            cout << (st.ok ? (st.message + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 7) {
            string src, dst;
            cout << "Enter source Node ID: ";
            if (!readLineSafe(src, reachedEof)) return;
            cout << "Enter destination Node ID: ";
            if (!readLineSafe(dst, reachedEof)) return;
            ShortestPathResult route;
            BackendStatus st = backend.findShortestRoute(token, src, dst, route);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            printShortestRoute(route);
        } else if (ch == 8) {
            string src, cmpId;
            cout << "Enter source Node ID (e.g., Maintenance Office NODE-101): ";
            if (!readLineSafe(src, reachedEof)) return;
            cout << "Enter Complaint ID (e.g., CMP-1001): ";
            if (!readLineSafe(cmpId, reachedEof)) return;
            ShortestPathResult route;
            BackendStatus st = backend.findRouteToComplaintBlock(token, src, cmpId, route);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            printShortestRoute(route);
        } else {
            inMenu = false;
        }
    }
}

void runWardenAnalyticsMenu(HostelBackend& backend, const string& token, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Warden Analytics & Reporting ---\n"
             << "1. Consolidated Hostel Overview (+ CSV Export)\n"
             << "2. Complaint Analytics (+ CSV Export)\n"
             << "3. Room Analytics (+ CSV Export)\n"
             << "4. Mess Demand Analytics (+ CSV Export)\n"
             << "5. Leave Analytics (+ CSV Export)\n"
             << "6. Back\nEnter choice (1-6): ";
        int ch = 0;
        if (!readMenuChoice(1, 6, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }
        if (ch == 1) {
            HostelOverview ov;
            BackendStatus st = backend.getHostelOverview(token, ov);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            cout << "\n=== Hostel Overview ===\n"
                 << "Approved Students   : " << ov.totalApprovedActiveStudents
                 << " (Pending Reg: " << ov.pendingStudentRegistrations << ")\n"
                 << "Occupancy           : " << ov.occupiedBeds << "/" << ov.totalActiveBedCapacity
                 << " (" << formatPercentOrNa(ov.hasOccupancyRate, ov.occupancyRatePercent) << "), Available: "
                 << ov.availableBeds << "\n"
                 << "Complaints          : " << ov.totalComplaints << " total | "
                 << ov.pendingComplaints << " pending | "
                 << ov.criticalActiveComplaints << " critical P1 active | "
                 << ov.escalatedComplaints << " escalated\n"
                 << "Mess Planned Today  : " << ov.messEstimatedMealsTotal << " meals on "
                 << ov.messSummaryDate << " (" << formatPercentOrNa(ov.hasMessParticipationRate, ov.messParticipationRatePercent) << ")\n"
                 << "Leaves              : " << ov.pendingLeaveRequests << " pending | "
                 << ov.studentsCurrentlyOnLeave << " currently on approved leave\n";
            string csvOut;
            backend.exportHostelOverviewCsv(token, ov, csvOut);
            cout << "\n--- CSV Export ---\n" << csvOut;
        } else if (ch == 2) {
            string cat, prio, blk;
            cout << "Category filter (blank for all): ";
            if (!readLineSafe(cat, reachedEof)) return;
            cout << "Priority filter (blank for all): ";
            if (!readLineSafe(prio, reachedEof)) return;
            cout << "Block name filter (blank for all): ";
            if (!readLineSafe(blk, reachedEof)) return;
            ComplaintAnalytics stats;
            BackendStatus st = backend.getComplaintAnalytics(token, 0, 0, cat, prio, blk, stats);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            string csvOut;
            backend.exportComplaintAnalyticsCsv(token, stats, csvOut);
            cout << "\nTotal: " << stats.totalComplaints << " | Pending: " << stats.pendingComplaints
                 << " | In Progress: " << stats.inProgressComplaints << " | Resolved: " << stats.resolvedComplaints
                 << " | Escalated: " << stats.escalatedOverdueComplaints << "\n"
                 << "Resolution Rate: " << formatPercentOrNa(stats.hasResolutionRate, stats.resolutionRatePercent)
                 << " | Mean Res. Minutes: "
                 << (stats.hasMeanResolutionMinutes ? to_string(static_cast<long long>(stats.meanResolutionMinutes)) : "N/A") << "\n"
                 << csvOut;
        } else if (ch == 3) {
            RoomAnalytics stats;
            BackendStatus st = backend.getRoomAnalytics(token, stats);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            string csvOut;
            backend.exportRoomAnalyticsCsv(token, stats, csvOut);
            cout << csvOut;
        } else if (ch == 4) {
            string fromD, toD;
            cout << "From date (YYYY-MM-DD): ";
            if (!readLineSafe(fromD, reachedEof)) return;
            cout << "To date (YYYY-MM-DD): ";
            if (!readLineSafe(toD, reachedEof)) return;
            MessAnalytics stats;
            BackendStatus st = backend.getMessAnalytics(token, fromD, toD, stats);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            string csvOut;
            backend.exportMessAnalyticsCsv(token, stats, csvOut);
            cout << csvOut;
        } else if (ch == 5) {
            LeaveAnalytics stats;
            BackendStatus st = backend.getLeaveAnalytics(token, 0, 0, stats);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            string csvOut;
            backend.exportLeaveAnalyticsCsv(token, stats, csvOut);
            cout << csvOut;
        } else {
            inMenu = false;
        }
    }
}

void runWardenComplaintMenu(HostelBackend& backend, const string& token, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Warden Complaint Management ---\n"
             << "1. View all complaints\n2. View prioritised queue\n3. Search by ID\n4. Filter\n"
             << "5. Update status\n6. Override priority\n7. View history\n8. Undo last status change\n9. Back\nEnter choice (1-9): ";
        int ch = 0;
        if (!readMenuChoice(1, 9, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }
        time_t now = time(nullptr);
        if (ch == 1) {
            vector<Complaint> list;
            backend.getAllComplaints(token, list, now);
            printComplaintList(list, now);
        } else if (ch == 2) {
            vector<Complaint> pending, inProg;
            backend.getPrioritizedComplaints(token, pending, inProg, now);
            cout << "\n--- Prioritised Pending ---\n";
            printComplaintList(pending, now);
            cout << "\n--- In Progress ---\n";
            printComplaintList(inProg, now);
        } else if (ch == 3) {
            string id;
            cout << "Complaint ID: ";
            if (!readLineSafe(id, reachedEof)) return;
            Complaint c;
            BackendStatus st = backend.findComplaintForWarden(token, id, c, now);
            if (st.ok) printComplaintDetailed(c, now);
            else cout << st.message << "\n";
        } else if (ch == 4) {
            string cat, prio, status, dl;
            cout << "Category (blank for any): "; if (!readLineSafe(cat, reachedEof)) return;
            cout << "Priority (blank for any): "; if (!readLineSafe(prio, reachedEof)) return;
            cout << "Status (blank for any): "; if (!readLineSafe(status, reachedEof)) return;
            cout << "Deadline State (blank for any): "; if (!readLineSafe(dl, reachedEof)) return;
            vector<Complaint> list;
            backend.filterComplaints(token, cat, prio, status, dl, list, now);
            printComplaintList(list, now);
        } else if (ch == 5) {
            string id, stStr, notes;
            cout << "Complaint ID: "; if (!readLineSafe(id, reachedEof)) return;
            cout << "New status (In Progress / Resolved): "; if (!readLineSafe(stStr, reachedEof)) return;
            if (stStr == "Resolved") {
                cout << "Resolution notes: "; if (!readLineSafe(notes, reachedEof)) return;
            }
            BackendStatus st = backend.updateComplaintStatus(token, id, stStr, notes, now);
            cout << (st.ok ? "Updated.\n" : ("Failed: " + st.message + "\n"));
        } else if (ch == 6) {
            string id, p, r;
            cout << "Complaint ID: "; if (!readLineSafe(id, reachedEof)) return;
            cout << "New priority (P1/P2/P3/P4): "; if (!readLineSafe(p, reachedEof)) return;
            cout << "Reason: "; if (!readLineSafe(r, reachedEof)) return;
            BackendStatus st = backend.overrideComplaintPriority(token, id, p, r, now);
            cout << (st.ok ? "Priority overridden.\n" : ("Failed: " + st.message + "\n"));
        } else if (ch == 7) {
            string id;
            cout << "Complaint ID (blank for all): "; if (!readLineSafe(id, reachedEof)) return;
            vector<ComplaintEvent> evs;
            backend.getComplaintHistory(token, id, evs, now);
            for (const auto& ev : evs) ev.display();
        } else if (ch == 8) {
            string r, undone;
            cout << "Undo reason: "; if (!readLineSafe(r, reachedEof)) return;
            BackendStatus st = backend.undoComplaintStatusChange(token, r, undone, now);
            cout << (st.ok ? ("Undid " + undone + "\n") : ("Failed: " + st.message + "\n"));
        } else {
            inMenu = false;
        }
    }
}

void runWardenRoomMenu(HostelBackend& backend, const string& token, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Warden Room Management ---\n"
             << "1. Create block\n2. Create room\n3. View blocks & rooms\n"
             << "4. Allocate student\n5. Vacate student\n6. Review pending transfers (FIFO)\n"
             << "7. Update room capacity\n8. Back\nEnter choice (1-8): ";
        int ch = 0;
        if (!readMenuChoice(1, 8, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }
        if (ch == 1) {
            string name, id;
            cout << "Block name: "; if (!readLineSafe(name, reachedEof)) return;
            BackendStatus st = backend.createBlock(token, name, id);
            cout << (st.ok ? ("Created: " + id + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 2) {
            string blkId, rmNo, rmId;
            int cap = 0;
            cout << "Block ID: "; if (!readLineSafe(blkId, reachedEof)) return;
            cout << "Room number: "; if (!readLineSafe(rmNo, reachedEof)) return;
            cout << "Capacity: ";
            if (!readMenuChoice(1, 1000, cap, reachedEof)) { if (reachedEof) return; continue; }
            BackendStatus st = backend.createRoom(token, blkId, rmNo, cap, rmId);
            cout << (st.ok ? ("Created: " + rmId + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 3) {
            vector<HostelBlock> blks;
            vector<Room> rms;
            backend.getAllBlocks(token, blks);
            backend.getAllRoomsForWarden(token, false, "", "", 0, rms);
            for (const auto& b : blks) b.display();
            for (const auto& r : rms) r.displayForWarden(r.getBlockId());
        } else if (ch == 4) {
            string stuId, rmId, allocId;
            cout << "Student ID: "; if (!readLineSafe(stuId, reachedEof)) return;
            cout << "Room ID: "; if (!readLineSafe(rmId, reachedEof)) return;
            BackendStatus st = backend.allocateStudent(token, stuId, rmId, allocId);
            cout << (st.ok ? ("Allocated: " + allocId + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 5) {
            string stuId;
            cout << "Student ID: "; if (!readLineSafe(stuId, reachedEof)) return;
            BackendStatus st = backend.vacateStudent(token, stuId);
            cout << (st.ok ? "Vacated.\n" : ("Failed: " + st.message + "\n"));
        } else if (ch == 6) {
            vector<RoomTransferRequest> pending;
            backend.getPendingTransfers(token, pending);
            if (pending.empty()) { cout << "No pending transfers.\n"; continue; }
            for (const auto& t : pending) t.display();
            string trfId, dec, note;
            cout << "Transfer ID (blank to cancel): "; if (!readLineSafe(trfId, reachedEof)) return;
            if (trfId.empty()) continue;
            cout << "Approve (a) or Reject (r)?: "; if (!readLineSafe(dec, reachedEof)) return;
            bool approve = (!dec.empty() && (dec[0] == 'a' || dec[0] == 'A'));
            cout << "Decision note: "; if (!readLineSafe(note, reachedEof)) return;
            BackendStatus st = backend.decideTransfer(token, trfId, approve, note);
            cout << (st.ok ? (st.message + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 7) {
            string rmId;
            int cap = 0;
            cout << "Room ID: "; if (!readLineSafe(rmId, reachedEof)) return;
            cout << "New capacity: ";
            if (!readMenuChoice(1, 1000, cap, reachedEof)) { if (reachedEof) return; continue; }
            BackendStatus st = backend.updateRoomCapacity(token, rmId, cap);
            cout << (st.ok ? "Updated.\n" : ("Failed: " + st.message + "\n"));
        } else {
            inMenu = false;
        }
    }
}

void runWardenMessMenu(HostelBackend& backend, const string& token, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Warden Mess Management ---\n"
             << "1. View weekly menu & deadlines\n2. Update menu slot\n"
             << "3. View meal demand summary\n4. View finalized counts & CSV export\n5. Back\nEnter choice (1-5): ";
        int ch = 0;
        if (!readMenuChoice(1, 5, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }
        if (ch == 1) {
            vector<MessMenuEntry> menu;
            vector<MealDeadline> dls;
            backend.getWeeklyMenu(token, "", menu, dls);
            for (const auto& e : menu) e.display();
            for (const auto& d : dls) d.display();
        } else if (ch == 2) {
            string wd, meal, text, en;
            cout << "Weekday: "; if (!readLineSafe(wd, reachedEof)) return;
            cout << "Meal: "; if (!readLineSafe(meal, reachedEof)) return;
            cout << "Menu description: "; if (!readLineSafe(text, reachedEof)) return;
            cout << "Enabled? (y/n): "; if (!readLineSafe(en, reachedEof)) return;
            bool enabled = (!en.empty() && (en[0] == 'y' || en[0] == 'Y'));
            BackendStatus st = backend.updateMenuEntry(token, wd, meal, text, enabled);
            cout << (st.ok ? "Menu updated.\n" : ("Failed: " + st.message + "\n"));
        } else if (ch == 3) {
            string d, m;
            cout << "Date (YYYY-MM-DD): "; if (!readLineSafe(d, reachedEof)) return;
            cout << "Meal: "; if (!readLineSafe(m, reachedEof)) return;
            MealDemandSummary s;
            BackendStatus st = backend.getMealDemandSummary(token, d, m, s);
            if (!st.ok) { cout << "Failed: " << st.message << "\n"; continue; }
            cout << (s.finalized ? "Finalized Planned Demand" : "Live Estimated Planned Demand")
                 << " | Eligible: " << s.eligibleResidents
                 << " | Opt-Outs: " << s.manualOptOuts
                 << " | Leaves: " << s.leaveExclusions
                 << " | Overlap: " << s.bothExcluded
                 << " | Expected: " << s.expectedCount << "\n";
        } else if (ch == 4) {
            vector<MealCountRecord> recs;
            string csv;
            backend.getFinalizedMealCounts(token, "", "", "", recs, csv);
            for (const auto& r : recs) r.display();
            cout << csv;
        } else {
            inMenu = false;
        }
    }
}

void runWardenLeaveMenu(HostelBackend& backend, const string& token, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Warden Leave Management ---\n"
             << "1. Review pending leave requests (FIFO)\n2. View scheduled active leaves\n"
             << "3. View all leaves\n4. Back\nEnter choice (1-4): ";
        int ch = 0;
        if (!readMenuChoice(1, 4, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }
        if (ch == 1) {
            vector<LeaveRequest> pending;
            backend.getPendingLeavesFifo(token, pending);
            if (pending.empty()) { cout << "No pending leaves.\n"; continue; }
            for (const auto& l : pending) l.display();
            string lvId, dec, note;
            cout << "Leave ID (blank to cancel): "; if (!readLineSafe(lvId, reachedEof)) return;
            if (lvId.empty()) continue;
            cout << "Approve (a) or Reject (r)?: "; if (!readLineSafe(dec, reachedEof)) return;
            bool approve = (!dec.empty() && (dec[0] == 'a' || dec[0] == 'A'));
            cout << "Decision note: "; if (!readLineSafe(note, reachedEof)) return;
            BackendStatus st = backend.decideLeave(token, lvId, approve, note);
            cout << (st.ok ? (st.message + "\n") : ("Failed: " + st.message + "\n"));
        } else if (ch == 2) {
            vector<LeaveRequest> list;
            backend.getScheduledActiveLeaves(token, list);
            for (const auto& l : list) l.display();
        } else if (ch == 3) {
            vector<LeaveRequest> list;
            backend.getAllLeaves(token, "", list);
            for (const auto& l : list) l.display();
        } else {
            inMenu = false;
        }
    }
}

void runWardenPortal(HostelBackend& backend, AuthSession& session, bool& reachedEof) {
    bool inPortal = true;
    while (inPortal) {
        cout << "\n=== Warden Menu (" << session.name << " | " << session.userId << ") ===\n"
             << "1. Student & Account Management\n"
             << "2. Complaint Management\n"
             << "3. Room Management\n"
             << "4. Mess Management\n"
             << "5. Leave Management\n"
             << "6. Campus Graph & Route Optimization\n"
             << "7. Analytics & Reports\n"
             << "8. My Profile & Password\n"
             << "9. Logout\nEnter choice (1-9): ";
        int ch = 0;
        if (!readMenuChoice(1, 9, ch, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid choice.\n";
            continue;
        }
        if (ch == 1) runWardenStudentAdminSubmenu(backend, session.token, reachedEof);
        else if (ch == 2) runWardenComplaintMenu(backend, session.token, reachedEof);
        else if (ch == 3) runWardenRoomMenu(backend, session.token, reachedEof);
        else if (ch == 4) runWardenMessMenu(backend, session.token, reachedEof);
        else if (ch == 5) runWardenLeaveMenu(backend, session.token, reachedEof);
        else if (ch == 6) runWardenCampusMenu(backend, session.token, reachedEof);
        else if (ch == 7) runWardenAnalyticsMenu(backend, session.token, reachedEof);
        else if (ch == 8) runProfileMenu(backend, session.token, reachedEof);
        else {
            backend.logout(session.token);
            cout << "Logged out.\n";
            inPortal = false;
        }
        if (reachedEof) return;
    }
}

} // namespace

int main(int argc, char* argv[]) {
    string dataDir = "data";
    for (int i = 1; i < argc; ++i) {
        string arg = argv[i];
        if (arg == "--data-dir") {
            if (i + 1 >= argc) {
                cerr << "Usage: hostelos [--data-dir <path>]\n";
                return 1;
            }
            dataDir = argv[++i];
        } else {
            cerr << "Unknown argument: " << arg << "\n";
            return 1;
        }
    }

    HostelBackend backend(dataDir);
    string initError;
    if (!backend.initialize(initError)) {
        cerr << "Startup error: " << initError << "\n"
             << "Existing CSV files were not modified. Fix or restore " << dataDir << "/ before retrying.\n";
        return 1;
    }

    cout << "======================================================\n";
    cout << "              Welcome to HostelOS (v2.0)              \n";
    cout << "   Complete Core Backend (Auth + 7 Modules + CSV)     \n";
    cout << "======================================================\n";

    bool reachedEof = false;

    // First-time Warden bootstrap allowed ONLY on a genuinely uninitialized installation
    if (backend.canRegisterInitialWarden()) {
        cout << "\n[First-Time Installation Setup]\n"
             << "No Warden account exists yet. Please create the initial Warden account.\n";
        while (backend.canRegisterInitialWarden() && !reachedEof) {
            string name, pass, wrdId;
            cout << "Enter Initial Warden Name: ";
            if (!readLineSafe(name, reachedEof)) break;
            cout << "Enter Initial Warden Password (min 8 chars): ";
            if (!readPasswordSafe(pass, reachedEof)) break;
            BackendStatus st = backend.registerInitialWarden(name, pass, wrdId);
            if (st.ok) {
                cout << "Initial Warden created! Your User ID is: " << wrdId << "\n";
            } else {
                cout << "Setup failed: " << st.message << "\n";
            }
        }
        if (reachedEof) {
            cout << "\nEnd of input reached. Exiting HostelOS.\n";
            return 0;
        }
    }

    bool running = true;
    while (running) {
        cout << "\n--- Main Menu ---\n"
             << "1. Login (Student or Warden)\n"
             << "2. Register New Student Account\n"
             << "3. Exit\nEnter choice (1-3): ";

        int choice = 0;
        if (!readMenuChoice(1, 3, choice, reachedEof)) {
            if (reachedEof) {
                cout << "\nEnd of input reached. Exiting HostelOS.\n";
                break;
            }
            cout << "Invalid input. Please enter 1, 2, or 3.\n";
            continue;
        }

        if (choice == 1) {
            string id, pass;
            cout << "Enter User ID / Student ID / Roll Number: ";
            if (!readLineSafe(id, reachedEof)) break;
            cout << "Enter Password: ";
            if (!readPasswordSafe(pass, reachedEof)) break;
            AuthSession session;
            BackendStatus st = backend.login(id, pass, session);
            if (!st.ok) {
                cout << "Login failed: " << st.message << "\n";
                continue;
            }
            if (session.role == "Warden") {
                runWardenPortal(backend, session, reachedEof);
            } else {
                runStudentPortal(backend, session, reachedEof);
            }
            if (reachedEof) {
                cout << "\nEnd of input reached. Exiting HostelOS.\n";
                break;
            }
        } else if (choice == 2) {
            string name, roll, pass, prefRoom, uId, sId;
            cout << "Enter Full Name: ";
            if (!readLineSafe(name, reachedEof)) break;
            cout << "Enter Roll Number: ";
            if (!readLineSafe(roll, reachedEof)) break;
            cout << "Enter Password (min 8 chars): ";
            if (!readPasswordSafe(pass, reachedEof)) break;
            cout << "Preferred Room ID (optional, blank if none): ";
            if (!readLineSafe(prefRoom, reachedEof)) break;
            BackendStatus st = backend.registerStudent(name, roll, pass, prefRoom, uId, sId);
            if (st.ok) {
                cout << "Registration submitted! Student ID: " << sId << " (User ID: " << uId
                     << "). Pending Warden approval before login.\n";
            } else {
                cout << "Registration failed: " << st.message << "\n";
            }
        } else {
            cout << "\nThank you for using HostelOS. Goodbye!\n";
            running = false;
        }
    }

    return 0;
}
