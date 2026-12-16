#include <cctype>
#include <ctime>
#include <iostream>
#include <string>
#include <vector>
#include "Student.h"
#include "Warden.h"
#include "Complaint.h"
#include "models/ComplaintEvent.h"
#include "models/HostelBlock.h"
#include "models/Room.h"
#include "models/RoomAllocation.h"
#include "models/RoomTransferRequest.h"
#include "models/MessMenuEntry.h"
#include "models/MealDeadline.h"
#include "models/MealPreference.h"
#include "models/MealCountRecord.h"
#include "models/LeaveRequest.h"
#include "managers/ComplaintManager.h"
#include "managers/RoomManager.h"
#include "managers/LeaveManager.h"
#include "managers/MessManager.h"
#include "storage/CsvUtils.h"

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

// Reads a non-negative integer (e.g., capacity or optional filter); blank returns defaultVal
bool readOptionalNonNegativeInt(int defaultVal, int& outVal, bool& reachedEof) {
    string trimmed;
    if (!readLineSafe(trimmed, reachedEof)) {
        return false;
    }
    if (trimmed.empty()) {
        outVal = defaultVal;
        return true;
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
    outVal = static_cast<int>(val);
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
    cout << "    Smart Hostel Management (OOP + DSA + CSV Layer)   \n";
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
        cout << "Enter specific issue title (provisional P3 & warden review unless safety hazard): ";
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

void runStudentRoomSubmenu(RoomManager& roomManager, const Student& student, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Student Room Management (" << student.getUserId() << ") ---\n";
        cout << "1. View available rooms\n";
        cout << "2. Search / filter rooms\n";
        cout << "3. View my current room & allocation history\n";
        cout << "4. Request room transfer\n";
        cout << "5. View my transfer requests\n";
        cout << "6. Back to Student Menu\n";
        cout << "Enter choice (1-6): ";

        int choice = 0;
        if (!readMenuChoice(1, 6, choice, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid input. Please enter a number from 1 to 6.\n";
            continue;
        }

        if (choice == 1) {
            vector<RoomAvailabilityView> views = roomManager.getPublicRooms(true);
            cout << "\n--- Available Rooms ---\n";
            if (views.empty()) {
                cout << "No available rooms at the moment.\n";
            } else {
                for (const auto& v : views) v.display();
            }
        } else if (choice == 2) {
            string blockFilter, roomNoFilter, availChoice;
            int minCap = 0;
            cout << "Filter by Block ID or Name (blank for any): ";
            if (!readLineSafe(blockFilter, reachedEof)) return;
            cout << "Filter by Room Number (blank for any): ";
            if (!readLineSafe(roomNoFilter, reachedEof)) return;
            cout << "Minimum capacity (blank for any): ";
            if (!readOptionalNonNegativeInt(0, minCap, reachedEof)) {
                if (reachedEof) return;
                cout << "Invalid capacity number.\n";
                continue;
            }
            cout << "Show only rooms with available beds? (y/n): ";
            if (!readLineSafe(availChoice, reachedEof)) return;
            bool onlyAvail = (!availChoice.empty() && (availChoice[0] == 'y' || availChoice[0] == 'Y'));

            vector<RoomAvailabilityView> views = roomManager.getPublicRooms(
                onlyAvail, blockFilter, roomNoFilter, minCap);
            if (views.empty()) {
                cout << "No matching rooms found.\n";
            } else {
                for (const auto& v : views) v.display();
            }
        } else if (choice == 3) {
            string roomDisp, roomId;
            cout << "\n--- Current Room Allocation ---\n";
            if (roomManager.getStudentActiveRoomDisplay(student.getUserId(), roomDisp, roomId)) {
                cout << "Allocated Room: " << roomDisp << " (Room ID: " << roomId << ")\n";
            } else {
                cout << "Status: Currently Unallocated.\n";
            }
            vector<RoomAllocation> hist;
            string err;
            if (roomManager.getStudentAllocationHistory(student.getUserId(), student.getUserId(), hist, err)) {
                cout << "\n--- Allocation History ---\n";
                if (hist.empty()) {
                    cout << "No allocation records.\n";
                } else {
                    for (const auto& a : hist) a.display();
                }
            }
        } else if (choice == 4) {
            string toRoomId, reason, trfId, err;
            cout << "Enter target Room ID (e.g., RM-1002): ";
            if (!readLineSafe(toRoomId, reachedEof)) return;
            cout << "Enter reason for transfer: ";
            if (!readLineSafe(reason, reachedEof)) return;
            if (roomManager.requestTransfer(student.getUserId(), toRoomId, reason, trfId, err)) {
                cout << "Transfer request submitted! Request ID: " << trfId << " (Status: Pending)\n";
            } else {
                cout << "Transfer request failed: " << err << "\n";
            }
        } else if (choice == 5) {
            vector<RoomTransferRequest> trfs;
            string err;
            if (roomManager.getStudentTransferHistory(student.getUserId(), student.getUserId(), trfs, err)) {
                cout << "\n--- My Transfer Requests ---\n";
                if (trfs.empty()) {
                    cout << "No transfer requests found.\n";
                } else {
                    for (const auto& t : trfs) t.display();
                }
            } else {
                cout << err << "\n";
            }
        } else if (choice == 6) {
            inMenu = false;
        }
    }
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

void runStudentMessSubmenu(MessManager& messManager, const Student& student, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Student Mess Management (" << student.getUserId() << ") ---\n";
        cout << "1. View weekly mess menu & opt-out deadlines\n";
        cout << "2. Opt out of a meal\n";
        cout << "3. Cancel a meal opt-out\n";
        cout << "4. View my meal opt-out preferences\n";
        cout << "5. Back to Student Menu\n";
        cout << "Enter choice (1-5): ";

        int choice = 0;
        if (!readMenuChoice(1, 5, choice, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid input. Please enter a number from 1 to 5.\n";
            continue;
        }

        if (choice == 1) {
            cout << "Filter by weekday (Monday..Sunday, blank for all): ";
            string dayFilter;
            if (!readLineSafe(dayFilter, reachedEof)) return;
            cout << "\n--- Weekly Mess Menu ---\n";
            vector<MessMenuEntry> entries = messManager.getWeeklyMenu(dayFilter);
            if (entries.empty()) cout << "No menu entries match filter.\n";
            for (const auto& e : entries) e.display();

            cout << "\n--- Meal Deadlines (Asia/Kolkata UTC+05:30) ---\n";
            for (const auto& d : messManager.getAllDeadlines()) d.display();
        } else if (choice == 2 || choice == 3) {
            string mealDate, meal, err;
            cout << "Enter meal date (YYYY-MM-DD): ";
            if (!readLineSafe(mealDate, reachedEof)) return;
            cout << "Enter meal (Breakfast / Lunch / Dinner): ";
            if (!readLineSafe(meal, reachedEof)) return;

            if (choice == 2) {
                if (messManager.optOutMeal(student.getUserId(), mealDate, meal, err)) {
                    cout << "Opt-out saved for " << meal << " on " << mealDate << ".\n";
                } else {
                    cout << "Opt-out failed: " << err << "\n";
                }
            } else {
                if (messManager.cancelOptOut(student.getUserId(), mealDate, meal, err)) {
                    cout << "Opt-out cancelled (marked attending) for " << meal << " on " << mealDate << ".\n";
                } else {
                    cout << "Cancellation failed: " << err << "\n";
                }
            }
        } else if (choice == 4) {
            vector<MealPreference> prefs;
            string err;
            if (messManager.getStudentPreferences(student.getUserId(), student.getUserId(), prefs, err)) {
                cout << "\n--- My Meal Preferences ---\n";
                if (prefs.empty()) {
                    cout << "No meal opt-out preferences recorded yet (default: attending all meals).\n";
                } else {
                    for (const auto& p : prefs) {
                        cout << p.getMealDate() << " | " << p.getMeal()
                             << " | Status: " << (p.isAttending() ? "Attending" : "Opted Out")
                             << " | Updated(UTC): " << CsvUtils::formatIsoUtc(p.getUpdatedAt()) << "\n";
                    }
                }
            } else {
                cout << err << "\n";
            }
        } else if (choice == 5) {
            inMenu = false;
        }
    }
}

void runStudentLeaveSubmenu(LeaveManager& leaveManager,
                            int tzOffsetMinutes,
                            const Student& student,
                            bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Student Leave Management (" << student.getUserId() << ") ---\n";
        cout << "1. Submit leave application\n";
        cout << "2. Edit pending leave application\n";
        cout << "3. Cancel pending leave application\n";
        cout << "4. View my leave history & search by Leave ID\n";
        cout << "5. Back to Student Menu\n";
        cout << "Enter choice (1-5): ";

        int choice = 0;
        if (!readMenuChoice(1, 5, choice, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid input. Please enter a number from 1 to 5.\n";
            continue;
        }

        if (choice == 1) {
            time_t depAt = 0, retAt = 0;
            if (!readLocalDateTimeUtc("Enter departure", tzOffsetMinutes, depAt, reachedEof)) {
                if (reachedEof) return;
                continue;
            }
            if (!readLocalDateTimeUtc("Enter expected return", tzOffsetMinutes, retAt, reachedEof)) {
                if (reachedEof) return;
                continue;
            }
            string reason, leaveId, err;
            cout << "Enter leave reason: ";
            if (!readLineSafe(reason, reachedEof)) return;

            if (leaveManager.submitLeave(student.getUserId(), depAt, retAt, reason, leaveId, err)) {
                cout << "Leave application submitted! Leave ID: " << leaveId << " (Status: Pending)\n";
            } else {
                cout << "Submission failed: " << err << "\n";
            }
        } else if (choice == 2) {
            string leaveId, newReason, err;
            cout << "Enter Pending Leave ID to edit (e.g., LV-1001): ";
            if (!readLineSafe(leaveId, reachedEof)) return;
            time_t newDep = 0, newRet = 0;
            if (!readLocalDateTimeUtc("Enter new departure", tzOffsetMinutes, newDep, reachedEof)) {
                if (reachedEof) return;
                continue;
            }
            if (!readLocalDateTimeUtc("Enter new expected return", tzOffsetMinutes, newRet, reachedEof)) {
                if (reachedEof) return;
                continue;
            }
            cout << "Enter updated leave reason: ";
            if (!readLineSafe(newReason, reachedEof)) return;

            if (leaveManager.editPendingLeave(student.getUserId(), leaveId, newDep, newRet, newReason, err)) {
                cout << "Pending leave " << leaveId << " updated.\n";
            } else {
                cout << "Edit failed: " << err << "\n";
            }
        } else if (choice == 3) {
            string leaveId, err;
            cout << "Enter Pending Leave ID to cancel (e.g., LV-1001): ";
            if (!readLineSafe(leaveId, reachedEof)) return;
            if (leaveManager.cancelLeave(student.getUserId(), leaveId, err)) {
                cout << "Leave request " << leaveId << " cancelled.\n";
            } else {
                cout << "Cancellation failed: " << err << "\n";
            }
        } else if (choice == 4) {
            cout << "Enter Leave ID to search (or leave blank for all your leaves): ";
            string leaveId, err;
            if (!readLineSafe(leaveId, reachedEof)) return;
            if (leaveId.empty()) {
                vector<LeaveRequest> leaves;
                if (leaveManager.getStudentLeaves(student.getUserId(), student.getUserId(), leaves, err)) {
                    cout << "\n--- My Leave Requests ---\n";
                    if (leaves.empty()) cout << "No leave requests found.\n";
                    for (const auto& l : leaves) l.display();
                } else {
                    cout << err << "\n";
                }
            } else {
                LeaveRequest found;
                if (leaveManager.findLeaveForStudent(student.getUserId(), leaveId, found, err)) {
                    found.display();
                } else {
                    cout << err << "\n";
                }
            }
        } else if (choice == 5) {
            inMenu = false;
        }
    }
}

void runStudentPortal(ComplaintManager& complaintManager,
                      RoomManager& roomManager,
                      MessManager& messManager,
                      LeaveManager& leaveManager,
                      const Student& student,
                      bool& reachedEof) {
    bool inStudentMenu = true;
    while (inStudentMenu) {
        string activeRoomDisp, activeRoomId;
        bool hasRoom = roomManager.getStudentActiveRoomDisplay(
            student.getUserId(), activeRoomDisp, activeRoomId);

        cout << "\n=== Student Menu (" << student.getName()
             << " | " << student.getUserId()
             << " | Room: " << (hasRoom ? activeRoomDisp : "Unallocated") << ") ===\n";
        cout << "1. Register a complaint\n";
        cout << "2. View personal complaints\n";
        cout << "3. Search personal complaint by ID\n";
        cout << "4. Track complaint status, priority, and deadline\n";
        cout << "5. Room Management\n";
        cout << "6. Mess Management\n";
        cout << "7. Leave Management\n";
        cout << "8. Return to main menu\n";
        cout << "Enter choice (1-8): ";

        int choice = 0;
        if (!readMenuChoice(1, 8, choice, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid input. Please enter a number from 1 to 8.\n";
            continue;
        }

        if (choice == 1) {
            if (!hasRoom) {
                cout << "Cannot register a room-specific complaint: you do not have an active room allocation yet.\n";
                continue;
            }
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

            if (complaintManager.registerComplaint(student.getUserId(), activeRoomDisp,
                                                   category, issue, description, isHazard,
                                                   cmpId, err)) {
                Complaint created;
                complaintManager.findComplaintForWarden(cmpId, created);
                cout << "\nComplaint registered successfully!\n";
                created.displayComplaint();
            } else {
                cout << "Registration failed: " << err << "\n";
            }
        } else if (choice == 2) {
            cout << "\n--- Your Complaints ---\n";
            printComplaintListSummary(complaintManager.getStudentComplaints(student.getUserId()), time(nullptr));
        } else if (choice == 3) {
            cout << "Enter Complaint ID (e.g., CMP-1001): ";
            string cmpId, err;
            if (!readLineSafe(cmpId, reachedEof)) return;
            Complaint found;
            if (complaintManager.findComplaintForStudent(cmpId, student.getUserId(), found, err)) {
                printComplaintDetailed(found, time(nullptr));
            } else {
                cout << err << "\n";
            }
        } else if (choice == 4) {
            cout << "Enter Complaint ID to track (e.g., CMP-1001): ";
            string cmpId, err;
            if (!readLineSafe(cmpId, reachedEof)) return;
            Complaint found;
            if (complaintManager.findComplaintForStudent(cmpId, student.getUserId(), found, err)) {
                printComplaintDetailed(found, time(nullptr));
                vector<ComplaintEvent> history;
                if (complaintManager.getComplaintHistoryForStudent(cmpId, student.getUserId(), history, err)) {
                    cout << "\n--- Complaint History ---\n";
                    for (const auto& ev : history) {
                        ev.display();
                    }
                }
            } else {
                cout << err << "\n";
            }
        } else if (choice == 5) {
            runStudentRoomSubmenu(roomManager, student, reachedEof);
            if (reachedEof) return;
        } else if (choice == 6) {
            runStudentMessSubmenu(messManager, student, reachedEof);
            if (reachedEof) return;
        } else if (choice == 7) {
            runStudentLeaveSubmenu(leaveManager, messManager.getTzOffsetMinutes(), student, reachedEof);
            if (reachedEof) return;
        } else if (choice == 8) {
            inStudentMenu = false;
        }
    }
}

void runWardenRoomSubmenu(RoomManager& roomManager, const Warden& warden, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Warden Room Management (" << warden.getUserId() << ") ---\n";
        cout << "1. Create hostel block\n";
        cout << "2. Create room in block\n";
        cout << "3. View all blocks & rooms (with occupants)\n";
        cout << "4. Search / filter rooms\n";
        cout << "5. Update room capacity / number / active status\n";
        cout << "6. Allocate student to room\n";
        cout << "7. Vacate student from room\n";
        cout << "8. Review pending transfer requests (FIFO)\n";
        cout << "9. View allocation & transfer history\n";
        cout << "10. Back to Warden Menu\n";
        cout << "Enter choice (1-10): ";

        int choice = 0;
        if (!readMenuChoice(1, 10, choice, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid input. Please enter a number from 1 to 10.\n";
            continue;
        }

        if (choice == 1) {
            string name, blkId, err;
            cout << "Enter block name (e.g., Block A): ";
            if (!readLineSafe(name, reachedEof)) return;
            if (roomManager.createBlock(warden.getUserId(), name, blkId, err)) {
                cout << "Created block '" << name << "' with ID: " << blkId << "\n";
            } else {
                cout << "Failed: " << err << "\n";
            }
        } else if (choice == 2) {
            string blkId, rmNo, rmId, err;
            int cap = 0;
            cout << "Enter Block ID (e.g., BLK-101): ";
            if (!readLineSafe(blkId, reachedEof)) return;
            cout << "Enter room number (e.g., 101): ";
            if (!readLineSafe(rmNo, reachedEof)) return;
            cout << "Enter capacity (positive integer, e.g., 1, 2, 3, 6): ";
            if (!readMenuChoice(1, 1000, cap, reachedEof)) {
                if (reachedEof) return;
                cout << "Invalid capacity. Must be a positive integer.\n";
                continue;
            }
            if (roomManager.createRoom(warden.getUserId(), blkId, rmNo, cap, rmId, err)) {
                cout << "Created room '" << rmNo << "' with ID: " << rmId << " (Capacity: " << cap << ")\n";
            } else {
                cout << "Failed: " << err << "\n";
            }
        } else if (choice == 3) {
            cout << "\n--- Hostel Summary ---\n";
            cout << "Total Active Capacity: " << roomManager.getTotalActiveCapacity()
                 << " | Occupied: " << roomManager.getTotalOccupiedBeds()
                 << " | Available: " << roomManager.getTotalAvailableBeds() << "\n";

            cout << "\n--- Hostel Blocks ---\n";
            vector<HostelBlock> blks = roomManager.getAllBlocks();
            if (blks.empty()) cout << "No blocks created yet.\n";
            for (const auto& b : blks) b.display();

            cout << "\n--- Rooms ---\n";
            vector<Room> rms = roomManager.getAllRoomsForWarden();
            if (rms.empty()) cout << "No rooms created yet.\n";
            for (const auto& r : rms) {
                r.displayForWarden(roomManager.getBlockDisplayName(r.getBlockId()));
            }
        } else if (choice == 4) {
            string blockFilter, roomNoFilter, availChoice;
            int minCap = 0;
            cout << "Filter by Block ID or Name (blank for any): ";
            if (!readLineSafe(blockFilter, reachedEof)) return;
            cout << "Filter by Room Number (blank for any): ";
            if (!readLineSafe(roomNoFilter, reachedEof)) return;
            cout << "Minimum capacity (blank for any): ";
            if (!readOptionalNonNegativeInt(0, minCap, reachedEof)) {
                if (reachedEof) return;
                cout << "Invalid capacity number.\n";
                continue;
            }
            cout << "Only available rooms? (y/n): ";
            if (!readLineSafe(availChoice, reachedEof)) return;
            bool onlyAvail = (!availChoice.empty() && (availChoice[0] == 'y' || availChoice[0] == 'Y'));

            vector<Room> rms = roomManager.getAllRoomsForWarden(
                onlyAvail, blockFilter, roomNoFilter, minCap);
            if (rms.empty()) {
                cout << "No matching rooms found.\n";
            } else {
                for (const auto& r : rms) {
                    r.displayForWarden(roomManager.getBlockDisplayName(r.getBlockId()));
                }
            }
        } else if (choice == 5) {
            cout << "1. Update room capacity\n2. Update room number\n3. Deactivate / Reactivate room\n4. Deactivate / Reactivate block\nEnter option (1-4): ";
            int sub = 0;
            if (!readMenuChoice(1, 4, sub, reachedEof)) {
                if (reachedEof) return;
                cout << "Invalid option.\n";
                continue;
            }
            string id, err;
            if (sub == 1) {
                int newCap = 0;
                cout << "Enter Room ID: ";
                if (!readLineSafe(id, reachedEof)) return;
                cout << "Enter new capacity: ";
                if (!readMenuChoice(1, 1000, newCap, reachedEof)) {
                    if (reachedEof) return;
                    cout << "Invalid capacity.\n";
                    continue;
                }
                if (roomManager.updateRoomCapacity(warden.getUserId(), id, newCap, err)) {
                    cout << "Room capacity updated.\n";
                } else {
                    cout << "Failed: " << err << "\n";
                }
            } else if (sub == 2) {
                string newNo;
                cout << "Enter Room ID: ";
                if (!readLineSafe(id, reachedEof)) return;
                cout << "Enter new room number: ";
                if (!readLineSafe(newNo, reachedEof)) return;
                if (roomManager.updateRoomNumber(warden.getUserId(), id, newNo, err)) {
                    cout << "Room number updated.\n";
                } else {
                    cout << "Failed: " << err << "\n";
                }
            } else if (sub == 3) {
                string act;
                cout << "Enter Room ID: ";
                if (!readLineSafe(id, reachedEof)) return;
                cout << "Activate (a) or Deactivate (d)?: ";
                if (!readLineSafe(act, reachedEof)) return;
                bool makeActive = (!act.empty() && (act[0] == 'a' || act[0] == 'A'));
                if (roomManager.setRoomActive(warden.getUserId(), id, makeActive, err)) {
                    cout << "Room status updated.\n";
                } else {
                    cout << "Failed: " << err << "\n";
                }
            } else {
                string act;
                cout << "Enter Block ID: ";
                if (!readLineSafe(id, reachedEof)) return;
                cout << "Activate (a) or Deactivate (d)?: ";
                if (!readLineSafe(act, reachedEof)) return;
                bool makeActive = (!act.empty() && (act[0] == 'a' || act[0] == 'A'));
                if (roomManager.setBlockActive(warden.getUserId(), id, makeActive, err)) {
                    cout << "Block status updated.\n";
                } else {
                    cout << "Failed: " << err << "\n";
                }
            }
        } else if (choice == 6) {
            string stuId, rmId, allocId, err;
            cout << "Enter Student ID (demo IDs: STU-101, STU-102, STU-103): ";
            if (!readLineSafe(stuId, reachedEof)) return;
            cout << "Enter Room ID (e.g., RM-1001): ";
            if (!readLineSafe(rmId, reachedEof)) return;
            if (roomManager.allocateStudent(warden.getUserId(), stuId, rmId, allocId, err)) {
                cout << "Allocated " << stuId << " to " << rmId << " (Allocation ID: " << allocId << ")\n";
            } else {
                cout << "Allocation failed: " << err << "\n";
            }
        } else if (choice == 7) {
            string stuId, err;
            cout << "Enter Student ID to vacate: ";
            if (!readLineSafe(stuId, reachedEof)) return;
            if (roomManager.removeStudentFromRoom(warden.getUserId(), stuId, err)) {
                cout << "Student " << stuId << " vacated from active room.\n";
            } else {
                cout << "Failed: " << err << "\n";
            }
        } else if (choice == 8) {
            vector<RoomTransferRequest> pending = roomManager.getPendingTransfersFifo();
            cout << "\n--- Pending Transfer Requests (FIFO Order) ---\n";
            if (pending.empty()) {
                cout << "No pending transfer requests.\n";
                continue;
            }
            for (const auto& t : pending) t.display();

            string trfId, decision, note, err;
            cout << "\nEnter Transfer ID to decide (or blank to cancel): ";
            if (!readLineSafe(trfId, reachedEof)) return;
            if (trfId.empty()) continue;
            cout << "Approve (a) or Reject (r)?: ";
            if (!readLineSafe(decision, reachedEof)) return;
            if (decision.empty() || (decision[0] != 'a' && decision[0] != 'A' &&
                                     decision[0] != 'r' && decision[0] != 'R')) {
                cout << "Invalid decision choice.\n";
                continue;
            }
            bool approve = (decision[0] == 'a' || decision[0] == 'A');
            cout << (approve ? "Enter optional decision note: " : "Enter mandatory rejection reason: ");
            if (!readLineSafe(note, reachedEof)) return;

            if (roomManager.decideTransfer(warden.getUserId(), trfId, approve, note, err)) {
                cout << "Transfer request " << trfId << (approve ? " approved." : " rejected.") << "\n";
            } else {
                cout << "Decision failed: " << err << "\n";
            }
        } else if (choice == 9) {
            cout << "\n--- All Allocation Records ---\n";
            vector<RoomAllocation> allocs = roomManager.getAllAllocations();
            if (allocs.empty()) cout << "No allocation records.\n";
            for (const auto& a : allocs) a.display();

            cout << "\n--- All Transfer Records ---\n";
            vector<RoomTransferRequest> trfs = roomManager.getAllTransfers();
            if (trfs.empty()) cout << "No transfer records.\n";
            for (const auto& t : trfs) t.display();
        } else if (choice == 10) {
            inMenu = false;
        }
    }
}

void runWardenMessSubmenu(MessManager& messManager,
                          const RoomManager& roomManager,
                          const LeaveManager& leaveManager,
                          const Warden& warden,
                          bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Warden Mess Management (" << warden.getUserId() << ") ---\n";
        cout << "1. View weekly mess menu & deadlines\n";
        cout << "2. Update weekly menu item / enabled flag\n";
        cout << "3. Configure meal deadline & service time\n";
        cout << "4. View meal demand summary (date & meal)\n";
        cout << "5. View finalized historical meal counts & formula-safe CSV export\n";
        cout << "6. Back to Warden Menu\n";
        cout << "Enter choice (1-6): ";

        int choice = 0;
        if (!readMenuChoice(1, 6, choice, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid input. Please enter a number from 1 to 6.\n";
            continue;
        }

        if (choice == 1) {
            cout << "\n--- Weekly Mess Menu ---\n";
            for (const auto& e : messManager.getWeeklyMenu()) e.display();
            cout << "\n--- Meal Deadlines (Asia/Kolkata UTC+05:30) ---\n";
            for (const auto& d : messManager.getAllDeadlines()) d.display();
        } else if (choice == 2) {
            string weekday, meal, menuText, enableIn, err;
            cout << "Enter weekday (Monday..Sunday): ";
            if (!readLineSafe(weekday, reachedEof)) return;
            cout << "Enter meal (Breakfast / Lunch / Dinner): ";
            if (!readLineSafe(meal, reachedEof)) return;
            cout << "Enter menu description: ";
            if (!readLineSafe(menuText, reachedEof)) return;
            cout << "Enabled? (y/n): ";
            if (!readLineSafe(enableIn, reachedEof)) return;
            bool enabled = (!enableIn.empty() && (enableIn[0] == 'y' || enableIn[0] == 'Y'));

            if (messManager.updateMenuEntry(warden.getUserId(), weekday, meal, menuText, enabled,
                                            roomManager, leaveManager, err)) {
                cout << "Menu updated successfully.\n";
            } else {
                cout << "Failed: " << err << "\n";
            }
        } else if (choice == 3) {
            string meal, cutoffTime, serviceTime, dayOffsetStr, err;
            cout << "Enter meal (Breakfast / Lunch / Dinner): ";
            if (!readLineSafe(meal, reachedEof)) return;
            cout << "Enter cutoff time (HH:MM, e.g., 22:00): ";
            if (!readLineSafe(cutoffTime, reachedEof)) return;
            cout << "Enter dayOffset (0 for same day, -1 for previous day): ";
            if (!readLineSafe(dayOffsetStr, reachedEof)) return;
            int dayOffset = 0;
            try {
                size_t pos = 0;
                dayOffset = stoi(dayOffsetStr, &pos);
                if (dayOffsetStr.empty() || pos != dayOffsetStr.size()) {
                    cout << "Invalid integer dayOffset.\n";
                    continue;
                }
            } catch (...) {
                cout << "Invalid integer dayOffset.\n";
                continue;
            }
            cout << "Enter meal service time (HH:MM, e.g., 07:30): ";
            if (!readLineSafe(serviceTime, reachedEof)) return;

            if (messManager.updateMealDeadline(warden.getUserId(), meal, cutoffTime, dayOffset, serviceTime,
                                               roomManager, leaveManager, err)) {
                cout << "Meal deadline updated successfully.\n";
            } else {
                cout << "Failed: " << err << "\n";
            }
        } else if (choice == 4) {
            string mealDate, meal, err;
            cout << "Enter date (YYYY-MM-DD): ";
            if (!readLineSafe(mealDate, reachedEof)) return;
            cout << "Enter meal (Breakfast / Lunch / Dinner): ";
            if (!readLineSafe(meal, reachedEof)) return;

            messManager.finalizeDueMealCounts(time(nullptr), roomManager, leaveManager, err);
            MealDemandSummary summary;
            if (messManager.getMealDemandSummary(mealDate, meal, roomManager, leaveManager, summary, err)) {
                cout << "\n--- Meal Demand (" << summary.mealDate << " " << summary.meal << ") ---\n";
                cout << "Status          : " << (summary.enabled ? "Enabled" : "Disabled")
                     << " | " << (summary.finalized ? "Finalized (Immutable)" : "Live Preview") << "\n";
                cout << "Cutoff (UTC)    : " << CsvUtils::formatIsoUtc(summary.cutoffAt) << "\n";
                cout << "Service (UTC)   : " << CsvUtils::formatIsoUtc(summary.serviceAt) << "\n";
                cout << "Eligible Res.   : " << summary.eligibleResidents << "\n";
                cout << "Manual Opt-Outs : " << summary.manualOptOuts << "\n";
                cout << "Approved Leave  : " << summary.leaveExclusions << "\n";
                cout << "Overlap (Both)  : " << summary.bothExcluded << " (counted once)\n";
                cout << "Expected Meals  : " << summary.expectedCount << "\n";
            } else {
                cout << "Failed: " << err << "\n";
            }
        } else if (choice == 5) {
            string fromDate, toDate, mealFilter, err;
            cout << "From date (YYYY-MM-DD, blank for any): ";
            if (!readLineSafe(fromDate, reachedEof)) return;
            cout << "To date (YYYY-MM-DD, blank for any): ";
            if (!readLineSafe(toDate, reachedEof)) return;
            cout << "Meal filter (Breakfast/Lunch/Dinner, blank for any): ";
            if (!readLineSafe(mealFilter, reachedEof)) return;

            messManager.finalizeDueMealCounts(time(nullptr), roomManager, leaveManager, err);
            vector<MealCountRecord> recs = messManager.getFinalizedCounts(fromDate, toDate, mealFilter);
            cout << "\n--- Finalized Meal Counts ---\n";
            if (recs.empty()) {
                cout << "No finalized counts recorded yet.\n";
            } else {
                for (const auto& r : recs) r.display();
                cout << "\n--- Formula-Safe Export CSV Preview ---\n";
                cout << messManager.exportFinalizedCountsReportCsv(fromDate, toDate, mealFilter);
            }
        } else if (choice == 6) {
            inMenu = false;
        }
    }
}

void runWardenLeaveSubmenu(LeaveManager& leaveManager, const Warden& warden, bool& reachedEof) {
    bool inMenu = true;
    while (inMenu) {
        cout << "\n--- Warden Leave Management (" << warden.getUserId() << ") ---\n";
        cout << "1. Review & decide pending leave requests (FIFO)\n";
        cout << "2. View scheduled active leaves right now\n";
        cout << "3. Search or filter leave requests\n";
        cout << "4. Back to Warden Menu\n";
        cout << "Enter choice (1-4): ";

        int choice = 0;
        if (!readMenuChoice(1, 4, choice, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid input. Please enter a number from 1 to 4.\n";
            continue;
        }

        if (choice == 1) {
            vector<LeaveRequest> pending = leaveManager.getPendingLeavesFifo();
            cout << "\n--- Pending Leave Requests (FIFO Order) ---\n";
            if (pending.empty()) {
                cout << "No pending leave requests.\n";
                continue;
            }
            for (const auto& l : pending) l.display();

            string leaveId, decision, note, err;
            cout << "\nEnter Leave ID to decide (or blank to return): ";
            if (!readLineSafe(leaveId, reachedEof)) return;
            if (leaveId.empty()) continue;

            cout << "Approve (a) or Reject (r)?: ";
            if (!readLineSafe(decision, reachedEof)) return;
            if (decision.empty() || (decision[0] != 'a' && decision[0] != 'A' &&
                                     decision[0] != 'r' && decision[0] != 'R')) {
                cout << "Invalid decision choice.\n";
                continue;
            }
            bool approve = (decision[0] == 'a' || decision[0] == 'A');
            cout << (approve ? "Enter optional decision note: " : "Enter mandatory rejection reason: ");
            if (!readLineSafe(note, reachedEof)) return;

            if (leaveManager.decideLeave(warden.getUserId(), leaveId, approve, note, err)) {
                cout << "Leave request " << leaveId << (approve ? " approved." : " rejected.") << "\n";
            } else {
                cout << "Decision failed: " << err << "\n";
            }
        } else if (choice == 2) {
            cout << "\n--- Scheduled Active Leaves (Approved Window Includes Now) ---\n";
            vector<LeaveRequest> active = leaveManager.getScheduledActiveLeaves(time(nullptr));
            if (active.empty()) cout << "No students are currently within an approved leave window.\n";
            for (const auto& l : active) l.display();
        } else if (choice == 3) {
            cout << "Enter Leave ID (or blank to filter all leaves): ";
            string leaveId, err;
            if (!readLineSafe(leaveId, reachedEof)) return;
            if (!leaveId.empty()) {
                LeaveRequest found;
                if (leaveManager.findLeaveForWarden(warden.getUserId(), leaveId, found, err)) {
                    found.display();
                } else {
                    cout << err << "\n";
                }
            } else {
                cout << "Status filter (Pending/Approved/Rejected/Cancelled, blank for any): ";
                string statusFilter;
                if (!readLineSafe(statusFilter, reachedEof)) return;
                vector<LeaveRequest> list = leaveManager.getAllLeaves(statusFilter);
                if (list.empty()) cout << "No matching leave requests.\n";
                for (const auto& l : list) l.display();
            }
        } else if (choice == 4) {
            inMenu = false;
        }
    }
}

void runWardenPortal(ComplaintManager& complaintManager,
                     RoomManager& roomManager,
                     MessManager& messManager,
                     LeaveManager& leaveManager,
                     const Warden& warden,
                     bool& reachedEof) {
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
        cout << "11. Room Management\n";
        cout << "12. Mess Management\n";
        cout << "13. Leave Management\n";
        cout << "14. Return to main menu\n";
        cout << "Enter choice (1-14): ";

        int choice = 0;
        if (!readMenuChoice(1, 14, choice, reachedEof)) {
            if (reachedEof) return;
            cout << "Invalid input. Please enter a number from 1 to 14.\n";
            continue;
        }

        time_t now = time(nullptr);
        if (choice == 1) {
            cout << "\n--- All Complaints ---\n";
            printComplaintListSummary(complaintManager.getAllComplaints(), now);
        } else if (choice == 2) {
            cout << "\n--- Prioritised Pending Queue (P1-P3 Heap, then P4 FIFO) ---\n";
            printComplaintListSummary(complaintManager.getPrioritizedPendingComplaints(), now);
            cout << "\n--- Active In-Progress Complaints ---\n";
            printComplaintListSummary(complaintManager.getInProgressComplaints(), now);
        } else if (choice == 3) {
            cout << "Enter Complaint ID: ";
            string cmpId;
            if (!readLineSafe(cmpId, reachedEof)) return;
            Complaint found;
            if (complaintManager.findComplaintForWarden(cmpId, found)) {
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
            printComplaintListSummary(complaintManager.filterComplaints(cat, prio, status, dl, now), now);
        } else if (choice == 5) {
            cout << "\n--- Approaching Deadlines (75% Target Reached) ---\n";
            printComplaintListSummary(complaintManager.getApproachingDeadlineComplaints(now), now);
        } else if (choice == 6) {
            cout << "\n--- Escalated & Overdue Complaints ---\n";
            printComplaintListSummary(complaintManager.getEscalatedComplaints(now), now);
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
            if (complaintManager.updateComplaintStatus(warden.getUserId(), cmpId, newStatus, notes, err)) {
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
            if (complaintManager.overrideComplaintPriority(warden.getUserId(), cmpId, newPrio, reason, err)) {
                cout << "Priority overridden and deadline recalculated.\n";
            } else {
                cout << "Override failed: " << err << "\n";
            }
        } else if (choice == 9) {
            cout << "Enter Complaint ID (or leave blank for full history): ";
            string cmpId;
            if (!readLineSafe(cmpId, reachedEof)) return;
            vector<ComplaintEvent> events = cmpId.empty()
                ? complaintManager.getAllHistory()
                : complaintManager.getComplaintHistory(cmpId);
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
            if (complaintManager.undoLastStatusChange(warden.getUserId(), reason, undoneId, err)) {
                cout << "Undid last status change for " << undoneId << " (reverted to Pending).\n";
            } else {
                cout << "Undo failed: " << err << "\n";
            }
        } else if (choice == 11) {
            runWardenRoomSubmenu(roomManager, warden, reachedEof);
            if (reachedEof) return;
        } else if (choice == 12) {
            runWardenMessSubmenu(messManager, roomManager, leaveManager, warden, reachedEof);
            if (reachedEof) return;
        } else if (choice == 13) {
            runWardenLeaveSubmenu(leaveManager, warden, reachedEof);
            if (reachedEof) return;
        } else if (choice == 14) {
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

    ComplaintManager complaintManager(dataDir);
    RoomManager roomManager(dataDir);
    LeaveManager leaveManager(dataDir);
    MessManager messManager(dataDir);
    string initError;

    if (!complaintManager.initialize(initError)) {
        cerr << "Startup error (Complaints): " << initError << "\n";
        cerr << "Existing CSV files were not modified. Please fix or restore "
             << dataDir << "/ before retrying.\n";
        return 1;
    }
    if (!roomManager.initialize(initError)) {
        cerr << "Startup error (Rooms): " << initError << "\n";
        cerr << "Existing CSV files were not modified. Please fix or restore "
             << dataDir << "/ before retrying.\n";
        return 1;
    }
    if (!leaveManager.initialize(initError)) {
        cerr << "Startup error (Leave): " << initError << "\n";
        cerr << "Existing CSV files were not modified. Please fix or restore "
             << dataDir << "/ before retrying.\n";
        return 1;
    }
    if (!messManager.initialize(roomManager, leaveManager, initError)) {
        cerr << "Startup error (Mess): " << initError << "\n";
        cerr << "Existing CSV files were not modified. Please fix or restore "
             << dataDir << "/ before retrying.\n";
        return 1;
    }

    // Clearly identified dummy demo accounts (full auth/registration comes in a later phase)
    Student demoStudent1("STU-101", "Aarav Sharma (Demo)", "Unallocated");
    Student demoStudent2("STU-102", "Diya Patel (Demo)", "Unallocated");
    Student demoStudent3("STU-103", "Kabir Mehta (Demo)", "Unallocated");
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
            auto roomLabel = [&](const string& stuId) -> string {
                string disp, rId;
                return roomManager.getStudentActiveRoomDisplay(stuId, disp, rId) ? disp : "Unallocated";
            };
            cout << "\nSelect Demo Student Account:\n";
            cout << "1. " << demoStudent1.getUserId() << " - " << demoStudent1.getName()
                 << " (" << roomLabel(demoStudent1.getUserId()) << ")\n";
            cout << "2. " << demoStudent2.getUserId() << " - " << demoStudent2.getName()
                 << " (" << roomLabel(demoStudent2.getUserId()) << ")\n";
            cout << "3. " << demoStudent3.getUserId() << " - " << demoStudent3.getName()
                 << " (" << roomLabel(demoStudent3.getUserId()) << ")\n";
            cout << "Enter choice (1-3): ";

            int stuChoice = 0;
            if (!readMenuChoice(1, 3, stuChoice, reachedEof)) {
                if (reachedEof) {
                    cout << "\nEnd of input reached. Exiting HostelOS.\n";
                    break;
                }
                cout << "Invalid student selection.\n";
                continue;
            }
            const Student& chosen = (stuChoice == 1)
                ? demoStudent1
                : ((stuChoice == 2) ? demoStudent2 : demoStudent3);
            runStudentPortal(complaintManager, roomManager, messManager, leaveManager, chosen, reachedEof);
            if (reachedEof) {
                cout << "\nEnd of input reached. Exiting HostelOS.\n";
                break;
            }
        } else if (choice == 2) {
            runWardenPortal(complaintManager, roomManager, messManager, leaveManager, demoWarden, reachedEof);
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
