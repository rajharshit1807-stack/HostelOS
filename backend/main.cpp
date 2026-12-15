#include <cctype>
#include <ctime>
#include <iostream>
#include <string>
#include <vector>
#include "Student.h"
#include "Warden.h"
#include "Complaint.h"
#include "models/ComplaintEvent.h"
#include "managers/ComplaintManager.h"

using namespace std;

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

// Reads a full line; sets reachedEof=true if input stream ends
bool readLineSafe(string& outLine, bool& reachedEof) {
    if (!getline(cin, outLine)) {
        reachedEof = true;
        return false;
    }
    outLine = trimWhitespace(outLine);
    return true;
}

// Parses a menu choice strictly within [minChoice, maxChoice] (rejects "1abc", blanks, etc.)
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

string formatDuration(long long seconds) {
    if (seconds < 0) {
        return "N/A";
    }
    long long hours = seconds / 3600;
    long long mins = (seconds % 3600) / 60;
    long long secs = seconds % 60;
    return to_string(hours) + "h " + to_string(mins) + "m " + to_string(secs) + "s";
}

void showWelcomeMessage() {
    cout << "======================================================\n";
    cout << "              Welcome to HostelOS (v2.0)              \n";
    cout << "  Smart Hostel Complaint Management (OOP + DSA + CSV) \n";
    cout << "======================================================\n";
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

void printComplaintListSummary(const vector<Complaint>& list, time_t now) {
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

bool selectCategoryAndIssue(string& outCategory, string& outIssue, bool& reachedEof) {
    cout << "\nSelect Complaint Category:\n";
    cout << "1. Electrical\n";
    cout << "2. Plumbing\n";
    cout << "3. Furniture\n";
    cout << "4. Cleaning\n";
    cout << "Enter category (1-4): ";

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
        issues = {"Unsafe bed", "Collapsed bed", "Broken study table", "Loose drawer handle", "Other"};
    } else {
        outCategory = "Cleaning";
        issues = {"Hazardous waste", "Routine room cleaning", "Other"};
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
        cout << "Enter specific issue title (will receive provisional P3 & warden review unless safety hazard): ";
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

void runStudentPortal(ComplaintManager& manager, const Student& student, bool& reachedEof) {
    bool inStudentMenu = true;
    while (inStudentMenu) {
        cout << "\n=== Student Menu (" << student.getName()
             << " | " << student.getUserId()
             << " | Room " << student.getRoomNumber() << ") ===\n";
        cout << "1. Register a complaint\n";
        cout << "2. View personal complaints\n";
        cout << "3. Search personal complaint by ID\n";
        cout << "4. Track complaint status, priority, and deadline\n";
        cout << "5. Return to main menu\n";
        cout << "Enter choice (1-5): ";

        int choice = 0;
        if (!readMenuChoice(1, 5, choice, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid input. Please enter a number from 1 to 5.\n";
            continue;
        }

        if (choice == 1) {
            string category, issue, description, hazardInput, cmpId, err;
            if (!selectCategoryAndIssue(category, issue, reachedEof)) {
                if (reachedEof) return;
                cout << "Invalid category or issue selection. Complaint not submitted.\n";
                continue;
            }
            cout << "Enter complaint description: ";
            if (!readLineSafe(description, reachedEof)) return;
            if (description.empty()) {
                cout << "Description cannot be empty.\n";
                continue;
            }
            cout << "Is this an immediate safety hazard? (y/n): ";
            if (!readLineSafe(hazardInput, reachedEof)) return;
            bool isHazard = (!hazardInput.empty() &&
                             (hazardInput[0] == 'y' || hazardInput[0] == 'Y'));

            if (manager.registerComplaint(student.getUserId(), student.getRoomNumber(),
                                          category, issue, description, isHazard,
                                          cmpId, err)) {
                Complaint created;
                manager.findComplaintForWarden(cmpId, created);
                cout << "\nComplaint registered successfully!\n";
                created.displayComplaint();
            } else {
                cout << "Registration failed: " << err << "\n";
            }
        } else if (choice == 2) {
            cout << "\n--- Your Complaints ---\n";
            printComplaintListSummary(manager.getStudentComplaints(student.getUserId()), time(nullptr));
        } else if (choice == 3) {
            cout << "Enter Complaint ID (e.g., CMP-1001): ";
            string cmpId, err;
            if (!readLineSafe(cmpId, reachedEof)) return;
            Complaint found;
            if (manager.findComplaintForStudent(cmpId, student.getUserId(), found, err)) {
                printComplaintDetailed(found, time(nullptr));
            } else {
                cout << err << "\n";
            }
        } else if (choice == 4) {
            cout << "Enter Complaint ID to track (e.g., CMP-1001): ";
            string cmpId, err;
            if (!readLineSafe(cmpId, reachedEof)) return;
            Complaint found;
            if (manager.findComplaintForStudent(cmpId, student.getUserId(), found, err)) {
                printComplaintDetailed(found, time(nullptr));
                vector<ComplaintEvent> history;
                if (manager.getComplaintHistoryForStudent(cmpId, student.getUserId(), history, err)) {
                    cout << "\n--- Complaint History ---\n";
                    for (const auto& ev : history) {
                        ev.display();
                    }
                }
            } else {
                cout << err << "\n";
            }
        } else if (choice == 5) {
            inStudentMenu = false;
        }
    }
}

void runWardenPortal(ComplaintManager& manager, const Warden& warden, bool& reachedEof) {
    bool inWardenMenu = true;
    while (inWardenMenu) {
        cout << "\n=== Warden Menu (" << warden.getName()
             << " | " << warden.getUserId() << ") ===\n";
        cout << "1.  View all complaints\n";
        cout << "2.  View prioritised active complaints\n";
        cout << "3.  Search complaint by ID\n";
        cout << "4.  Filter complaint records\n";
        cout << "5.  View approaching deadlines (75% warning)\n";
        cout << "6.  View escalated and overdue complaints\n";
        cout << "7.  Update complaint status\n";
        cout << "8.  Override complaint priority\n";
        cout << "9.  View complaint history\n";
        cout << "10. Undo eligible status change\n";
        cout << "11. Return to main menu\n";
        cout << "Enter choice (1-11): ";

        int choice = 0;
        if (!readMenuChoice(1, 11, choice, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid input. Please enter a number from 1 to 11.\n";
            continue;
        }

        time_t now = time(nullptr);
        if (choice == 1) {
            cout << "\n--- All Complaints ---\n";
            printComplaintListSummary(manager.getAllComplaints(), now);
        } else if (choice == 2) {
            cout << "\n--- Prioritised Pending Queue (P1-P3 Heap, then P4 FIFO) ---\n";
            printComplaintListSummary(manager.getPrioritizedPendingComplaints(), now);
            cout << "\n--- Active In-Progress Complaints ---\n";
            printComplaintListSummary(manager.getInProgressComplaints(), now);
        } else if (choice == 3) {
            cout << "Enter Complaint ID: ";
            string cmpId;
            if (!readLineSafe(cmpId, reachedEof)) return;
            Complaint found;
            if (manager.findComplaintForWarden(cmpId, found)) {
                printComplaintDetailed(found, now);
            } else {
                cout << "Complaint ID '" << cmpId << "' not found.\n";
            }
        } else if (choice == 4) {
            string cat, prio, status, dl;
            cout << "Category filter (Electrical/Plumbing/Furniture/Cleaning, blank for any): ";
            if (!readLineSafe(cat, reachedEof)) return;
            cout << "Priority filter (P1/P2/P3/P4, blank for any): ";
            if (!readLineSafe(prio, reachedEof)) return;
            cout << "Status filter (Pending/In Progress/Resolved, blank for any): ";
            if (!readLineSafe(status, reachedEof)) return;
            cout << "Deadline state filter (On Track/Warning/Escalated/Resolved, blank for any): ";
            if (!readLineSafe(dl, reachedEof)) return;
            printComplaintListSummary(manager.filterComplaints(cat, prio, status, dl, now), now);
        } else if (choice == 5) {
            cout << "\n--- Approaching Deadlines (75% Target Reached) ---\n";
            printComplaintListSummary(manager.getApproachingDeadlineComplaints(now), now);
        } else if (choice == 6) {
            cout << "\n--- Escalated & Overdue Complaints ---\n";
            printComplaintListSummary(manager.getEscalatedComplaints(now), now);
        } else if (choice == 7) {
            string cmpId, newStatus, notes, err;
            cout << "Enter Complaint ID: ";
            if (!readLineSafe(cmpId, reachedEof)) return;
            cout << "Enter new status (In Progress / Resolved): ";
            if (!readLineSafe(newStatus, reachedEof)) return;
            if (newStatus == "Resolved") {
                cout << "Enter resolution notes: ";
                if (!readLineSafe(notes, reachedEof)) return;
            }
            if (manager.updateComplaintStatus(warden.getUserId(), cmpId, newStatus, notes, err)) {
                cout << "Status updated and saved successfully.\n";
            } else {
                cout << "Update failed: " << err << "\n";
            }
        } else if (choice == 8) {
            string cmpId, newPrio, reason, err;
            cout << "Enter Complaint ID: ";
            if (!readLineSafe(cmpId, reachedEof)) return;
            cout << "Enter new priority (P1/P2/P3/P4): ";
            if (!readLineSafe(newPrio, reachedEof)) return;
            cout << "Enter mandatory reason for override: ";
            if (!readLineSafe(reason, reachedEof)) return;
            if (manager.overrideComplaintPriority(warden.getUserId(), cmpId, newPrio, reason, err)) {
                cout << "Priority overridden and deadline recalculated.\n";
            } else {
                cout << "Override failed: " << err << "\n";
            }
        } else if (choice == 9) {
            cout << "Enter Complaint ID (or leave blank for full history): ";
            string cmpId;
            if (!readLineSafe(cmpId, reachedEof)) return;
            vector<ComplaintEvent> events = cmpId.empty()
                ? manager.getAllHistory()
                : manager.getComplaintHistory(cmpId);
            if (events.empty()) {
                cout << "No history events found.\n";
            } else {
                for (const auto& ev : events) {
                    ev.display();
                }
            }
        } else if (choice == 10) {
            string reason, undoneId, err;
            cout << "Enter reason for undo: ";
            if (!readLineSafe(reason, reachedEof)) return;
            if (manager.undoLastStatusChange(warden.getUserId(), reason, undoneId, err)) {
                cout << "Undid last status change for " << undoneId << " (reverted to Pending).\n";
            } else {
                cout << "Undo failed: " << err << "\n";
            }
        } else if (choice == 11) {
            inWardenMenu = false;
        }
    }
}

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
            cerr << "Unknown argument: " << arg << "\nUsage: hostelos [--data-dir <path>]\n";
            return 1;
        }
    }

    ComplaintManager manager(dataDir);
    string initError;
    if (!manager.initialize(initError)) {
        cerr << "Startup error: " << initError << "\n";
        cerr << "Existing CSV files were not modified. Please fix or restore "
             << dataDir << "/ before retrying.\n";
        return 1;
    }

    // Clearly identified dummy demo accounts (full auth/registration comes in a later phase)
    Student demoStudent1("STU-101", "Aarav Sharma (Demo)", "B-204");
    Student demoStudent2("STU-102", "Diya Patel (Demo)", "A-105");
    Warden demoWarden("WRD-01", "Dr. Rajesh Verma (Demo)", "All Blocks");

    showWelcomeMessage();

    bool isRunning = true;
    bool reachedEof = false;

    while (isRunning) {
        cout << "\n--- Main Menu ---\n";
        cout << "1. Student Login (Demo Account)\n";
        cout << "2. Warden Login (Demo Account)\n";
        cout << "3. Exit\n";
        cout << "Enter your choice (1-3): ";

        int choice = 0;
        if (!readMenuChoice(1, 3, choice, reachedEof)) {
            if (reachedEof) {
                cout << "\nEnd of input reached. Exiting HostelOS.\n";
                break;
            }
            cout << "Invalid input. Please enter a number from 1 to 3.\n";
            continue;
        }

        if (choice == 1) {
            cout << "\nSelect Demo Student Account:\n";
            cout << "1. " << demoStudent1.getUserId() << " - " << demoStudent1.getName()
                 << " (Room " << demoStudent1.getRoomNumber() << ")\n";
            cout << "2. " << demoStudent2.getUserId() << " - " << demoStudent2.getName()
                 << " (Room " << demoStudent2.getRoomNumber() << ")\n";
            cout << "Enter choice (1-2): ";
            int stuChoice = 0;
            if (!readMenuChoice(1, 2, stuChoice, reachedEof)) {
                if (reachedEof) {
                    cout << "\nEnd of input reached. Exiting HostelOS.\n";
                    break;
                }
                cout << "Invalid student selection.\n";
                continue;
            }
            runStudentPortal(manager, stuChoice == 1 ? demoStudent1 : demoStudent2, reachedEof);
            if (reachedEof) {
                cout << "\nEnd of input reached. Exiting HostelOS.\n";
                break;
            }
        } else if (choice == 2) {
            runWardenPortal(manager, demoWarden, reachedEof);
            if (reachedEof) {
                cout << "\nEnd of input reached. Exiting HostelOS.\n";
                break;
            }
        } else if (choice == 3) {
            cout << "\nThank you for using HostelOS. Goodbye!\n";
            isRunning = false;
        }
    }

    return 0;
}
