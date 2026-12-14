# Product Requirements Document (PRD)

## HostelOS
**Priority-Based Smart Hostel Management System**

**Version:** 1.0  
**Development Type:** Individual Project  
**Project Level:** B.Tech – Semester 3  
**Status:** Planning Phase

## 1. Project Overview

HostelOS is a web-based hostel complaint and maintenance management system designed to simplify communication between students, wardens and maintenance staff.

The system uses C++, Object-Oriented Programming and Data Structures and Algorithms to manage complaints efficiently according to their urgency.

## 2. Problem Statement

Traditional hostel management systems rely heavily on manual complaint registers and verbal communication. This results in delayed complaint resolution, poor record management and a lack of transparency.

HostelOS aims to solve these problems through a centralized digital platform.

## 3. Project Objectives

- Automate hostel complaint management.
- Prioritize complaints according to their severity.
- Enable efficient searching and retrieval of complaints.
- Provide separate interfaces for students, wardens and staff.
- Maintain permanent records using CSV file handling.
- Implement practical applications of OOP and DSA.
- Develop a simple and responsive website interface.

## 4. Functional Requirements

### Student Module
- Student login.
- Register new complaints.
- Select complaint category.
- Generate a unique complaint ID.
- Track complaint status.
- View previous complaints.

### Warden Module
- Warden login.
- View all registered complaints.
- Review complaints according to priority.
- Assign complaints to maintenance staff.
- Update complaint status.
- Undo the last supported administrative action.
- View basic complaint statistics.

### Staff Module
- Staff login.
- View assigned complaints.
- Update work progress.
- Mark complaints as resolved.
- Submit resolution notes.

## 5. Priority Management

| Priority | Severity | Example |
|---|---|---|
| P1 | Critical | Electrical short circuit |
| P2 | High | Major water leakage |
| P3 | Medium | Fan or furniture repair |
| P4 | Low | Routine cleaning |

Priority will be determined using complaint category and severity.

## 6. Data Structures

| Data Structure | Application |
|---|---|
| Binary Heap | Priority-based complaint processing |
| Hash Table | Fast complaint ID searching |
| FIFO Queue | Routine maintenance requests |
| Stack | Undo previous supported actions |

## 7. Object-Oriented Programming

The proposed classes are:

- User
- Student
- Warden
- Staff
- Complaint
- ComplaintManager
- FileManager

The system will implement encapsulation, inheritance, abstraction and polymorphism wherever appropriate.

## 8. Technology Stack

- Backend: C++
- Frontend: HTML, CSS and JavaScript
- Web Framework: Crow
- Storage: CSV files
- Version Control: Git and GitHub Desktop
- Development Environment: VS Code and Antigravity

## 9. Data Storage

The following CSV files will be maintained:

- users.csv
- complaints.csv
- history.csv

Data must remain available after restarting the application. Passwords must not be stored in plaintext, and only sample user data will be used during development.

## 10. Non-Functional Requirements

- Simple and user-friendly interface.
- Efficient complaint processing.
- Persistent data storage.
- Input validation.
- Modular and readable source code.
- Role-based access control.
- Responsive website layout.

## 11. Project Scope

### Included
- Complaint management
- Priority-based processing
- Student, warden and staff dashboards
- Complaint searching
- Complaint history
- CSV file handling
- Basic analytics

### Excluded from Version 1.0
- Online payments
- Artificial intelligence
- Mobile application
- Biometric authentication
- Cloud deployment
- Multi-hostel management

## 12. Development Roadmap

1. Project planning and requirement analysis.
2. C++ class design.
3. Data structure implementation.
4. Complaint management logic.
5. CSV file handling.
6. Backend testing.
7. Frontend development.
8. Frontend and backend integration.
9. Final testing and documentation.

## 13. Acceptance Criteria

- Students can register complaints successfully.
- Each complaint receives a unique ID.
- Higher-priority complaints are processed first.
- Complaints can be searched using their IDs.
- Routine requests follow FIFO ordering.
- Wardens can undo supported administrative actions.
- Staff can resolve assigned complaints.
- Unauthorized users cannot access restricted modules.
- Records remain available after restarting the application.

## 14. Expected Outcome

A functional, priority-based hostel management website demonstrating the practical implementation of C++, OOP, DSA and file handling through a real-world problem.