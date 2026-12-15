#include <iostream>
#include <limits>
#include "Student.h"
#include "Warden.h"
#include "MaintenanceStaff.h"
#include "Complaint.h"

using namespace std;

// Displays the welcome banner for HostelOS
void showWelcomeMessage() {
    cout << "==============================================\n";
    cout << "          Welcome to HostelOS (v1.0)          \n";
    cout << "  Priority-Based Smart Hostel Management System\n";
    cout << "==============================================\n";
}

// Displays the main menu options based on the PRD modules
void showMainMenu() {
    cout << "\n--- Main Menu ---\n";
    cout << "1. Student Login\n";
    cout << "2. Warden Login\n";
    cout << "3. Maintenance Staff Login\n";
    cout << "4. Exit\n";
    cout << "Enter your choice (1-4): ";
}

int main() {
    int choice = 0;
    bool isRunning = true;

    // Sample dummy objects for testing the OOP structure
    Student sampleStudent("STU-101", "Aarav Sharma", "B-204");
    Warden sampleWarden("WRD-01", "Dr. Rajesh Verma", "Block B");
    MaintenanceStaff sampleStaff("STF-11", "Ramesh Kumar", "Electrical");
    Complaint sampleComplaint(
        "CMP-1001",
        sampleStudent.getUserId(),
        sampleStudent.getRoomNumber(),
        "Electrical",
        "Sparking in wall socket near study desk"
    );

    showWelcomeMessage();

    // Keep showing the menu until the user chooses to exit or end-of-input is reached
    while (isRunning) {
        showMainMenu();

        if (!(cin >> choice)) {
            // Stop cleanly if end-of-input (EOF) is reached
            if (cin.eof()) {
                cout << "\nEnd of input reached. Exiting HostelOS.\n";
                break;
            }

            // Otherwise reset stream and discard the invalid line
            cin.clear();
            cin.ignore(numeric_limits<streamsize>::max(), '\n');

            // Check again in case invalid input ended right at EOF
            if (cin.eof()) {
                cout << "\nEnd of input reached. Exiting HostelOS.\n";
                break;
            }

            cout << "\nInvalid input. Please enter a number between 1 and 4.\n";
            continue;
        }

        // Handle the user's menu selection
        switch (choice) {
            case 1:
                cout << "\n--- Student Module (Sample Test) ---\n";
                sampleStudent.displayInfo();
                cout << "\nSample Registered Complaint:\n";
                sampleComplaint.displayComplaint();
                break;

            case 2:
                cout << "\n--- Warden Module (Sample Test) ---\n";
                sampleWarden.displayInfo();
                cout << "Warden features (prioritized view, assign staff, undo) coming next.\n";
                break;

            case 3:
                cout << "\n--- Staff Module (Sample Test) ---\n";
                sampleStaff.displayInfo();
                cout << "Staff features (view assigned tasks, resolve complaints) coming next.\n";
                break;

            case 4:
                cout << "\nThank you for using HostelOS. Goodbye!\n";
                isRunning = false;
                break;

            default:
                cout << "\nInvalid choice. Please select an option from 1 to 4.\n";
                break;
        }
    }

    return 0;
}
