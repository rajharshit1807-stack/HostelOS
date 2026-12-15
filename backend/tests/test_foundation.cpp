#include <cassert>
#include <ctime>
#include <iostream>
#include "User.h"
#include "Student.h"
#include "Warden.h"
#include "Complaint.h"

int main() {
    // 1. User, Student, and Warden validation (userId and role are immutable after construction)
    Student badStudent("", "Aarav", "B-204");
    assert(!badStudent.isValid());
    Student badStudent2("STU-102", "   ", "B-204");
    assert(!badStudent2.isValid());
    Student badStudent3("STU-103", "Aarav", "");
    assert(!badStudent3.isValid());

    Warden badWarden("WRD-01", "Rajesh", "   ");
    assert(!badWarden.isValid());

    Student validStudent("STU-101", "Aarav", "B-204");
    assert(validStudent.isValid());
    assert(validStudent.getUserId() == "STU-101");
    assert(validStudent.getRole() == "Student");
    assert(!validStudent.setName(""));
    assert(validStudent.setName("Aarav Sharma") && validStudent.getName() == "Aarav Sharma");

    Warden validWarden("WRD-01", "Dr. Verma", "Block B");
    assert(validWarden.isValid() && validWarden.getRole() == "Warden");

    // 2. Complaint required fields, category, and submission timestamp validation
    const std::time_t t0 = 1765800000;

    Complaint cMissingId("", "STU-101", "B-204", "Electrical", "Faulty tubelight", "Tube light flickers", false, t0);
    assert(!cMissingId.isValid());

    Complaint cMissingDesc("CMP-1000", "STU-101", "B-204", "Electrical", "Faulty tubelight", "   ", false, t0);
    assert(!cMissingDesc.isValid());

    Complaint cMissingIssue("CMP-1000", "STU-101", "B-204", "Electrical", "", "Tube light flickers", false, t0);
    assert(!cMissingIssue.isValid());

    Complaint cBadCat("CMP-1000", "STU-101", "B-204", "Internet", "WiFi down", "No connection", false, t0);
    assert(!cBadCat.isValid());

    Complaint cBadTimestampZero("CMP-1000", "STU-101", "B-204", "Electrical", "Faulty tubelight", "Flickers", false, 0);
    assert(!cBadTimestampZero.isValid());

    Complaint cBadTimestampNeg("CMP-1000", "STU-101", "B-204", "Electrical", "Faulty tubelight", "Flickers", false, -100);
    assert(!cBadTimestampNeg.isValid());

    // 3. Rule-based priority assignment including split individual issue names
    Complaint e1a("CMP-1001", "STU-101", "B-204", "Electrical", "Short circuit", "Sparks in socket", false, t0);
    Complaint e1b("CMP-1002", "STU-101", "B-204", "Electrical", "Exposed live wire", "Bare wire near bed", false, t0);
    Complaint e2("CMP-1003", "STU-101", "B-204", "Electrical", "Complete room power failure", "No electricity", false, t0);
    Complaint e3("CMP-1004", "STU-101", "B-204", "Electrical", "Faulty tubelight", "Tubelight dead", false, t0);
    assert(e1a.isValid() && e1a.getPriority() == "P1" && !e1a.getNeedsWardenReview());
    assert(e1b.isValid() && e1b.getPriority() == "P1" && !e1b.getNeedsWardenReview());
    assert(e2.isValid() && e2.getPriority() == "P2");
    assert(e3.isValid() && e3.getPriority() == "P3");

    Complaint p1("CMP-1005", "STU-101", "B-204", "Plumbing", "Severe flooding", "Water entering room", false, t0);
    Complaint p2a("CMP-1006", "STU-101", "B-204", "Plumbing", "Water supply unavailable", "No water in taps", false, t0);
    Complaint p2b("CMP-1007", "STU-101", "B-204", "Plumbing", "Overflowing toilet", "Toilet overflowing", false, t0);
    Complaint p3("CMP-1008", "STU-101", "B-204", "Plumbing", "Leaking tap", "Washbasin tap drips", false, t0);
    assert(p1.getPriority() == "P1");
    assert(p2a.getPriority() == "P2" && !p2a.getNeedsWardenReview());
    assert(p2b.getPriority() == "P2" && !p2b.getNeedsWardenReview());
    assert(p3.getPriority() == "P3");

    Complaint f2a("CMP-1009", "STU-101", "B-204", "Furniture", "Unsafe bed", "Bed frame loose", false, t0);
    Complaint f2b("CMP-1010", "STU-101", "B-204", "Furniture", "Collapsed bed", "Bed slat collapsed", false, t0);
    Complaint f1Haz("CMP-1011", "STU-101", "B-204", "Furniture", "Unsafe bed", "Top bunk tilting dangerously", true, t0);
    Complaint f3("CMP-1012", "STU-101", "B-204", "Furniture", "Broken study table", "Table leg broken", false, t0);
    Complaint f4("CMP-1013", "STU-101", "B-204", "Furniture", "Loose drawer handle", "Handle screw loose", false, t0);
    assert(f2a.getPriority() == "P2" && !f2a.getNeedsWardenReview());
    assert(f2b.getPriority() == "P2" && !f2b.getNeedsWardenReview());
    assert(f1Haz.getPriority() == "P1" && f1Haz.isSafetyHazard());
    assert(f3.getPriority() == "P3");
    assert(f4.getPriority() == "P4");

    Complaint cl1("CMP-1014", "STU-101", "B-204", "Cleaning", "Hazardous waste", "Broken glass spill", false, t0);
    Complaint cl4("CMP-1015", "STU-101", "B-204", "Cleaning", "Routine room cleaning", "Sweeping needed", false, t0);
    assert(cl1.getPriority() == "P1");
    assert(cl4.getPriority() == "P4");

    // Unknown issue -> provisional P3 + warden review flag; unknown + safety hazard -> P1
    Complaint unk("CMP-1016", "STU-101", "B-204", "Electrical", "Other", "Buzzing from switchboard", false, t0);
    assert(unk.isValid() && unk.getPriority() == "P3" && unk.getNeedsWardenReview());

    Complaint unkHaz("CMP-1017", "STU-101", "B-204", "Plumbing", "Other", "Hot water pipe bursting", true, t0);
    assert(unkHaz.isValid() && unkHaz.getPriority() == "P1");

    // 4. Deadline & warning/escalation calculations (P1=1h, P2=4h, P3=24h, P4=24h)
    assert(e1a.getDeadlineAt() - t0 == 3600);
    assert(e1a.getWarningAt() - t0 == 2700); // 45 min
    assert(!e1a.isApproachingDeadline(t0 + 2699) && !e1a.isEscalated(t0 + 2699));
    assert(e1a.isApproachingDeadline(t0 + 2700) && !e1a.isEscalated(t0 + 2700));
    assert(!e1a.isApproachingDeadline(t0 + 3600) && e1a.isEscalated(t0 + 3600));
    assert(e1a.getOverdueSeconds(t0 + 3900) == 300);

    assert(e2.getDeadlineAt() - t0 == 4 * 3600);
    assert(e2.getWarningAt() - t0 == 3 * 3600); // 3h

    assert(e3.getDeadlineAt() - t0 == 24 * 3600);
    assert(e3.getWarningAt() - t0 == 18 * 3600); // 18h
    assert(e3.isApproachingDeadline(t0 + 18 * 3600));
    assert(e3.isEscalated(t0 + 24 * 3600));

    assert(cl4.getDeadlineAt() - t0 == 24 * 3600);
    assert(cl4.getWarningAt() - t0 == 18 * 3600);

    // 5. Priority override guards: safety hazards stay P1, explicit reason required, valid timestamps
    assert(!f1Haz.setPriority("P2", "Trying to downgrade hazard", t0 + 100));
    assert(f1Haz.getPriority() == "P1");
    assert(f1Haz.setPriority("P1", "Confirmed immediate hazard", t0 + 100));

    // Timestamp earlier than creation or last update must be rejected
    assert(!unk.setPriority("P2", "Before creation", t0 - 1));
    assert(!unk.setPriority("P2", "Invalid zero time", 0));

    const std::time_t overrideTime = t0 + 2 * 3600;
    assert(unk.setPriority("P2", "Confirmed urgent buzzing", overrideTime));
    assert(unk.getPriority() == "P2");
    assert(!unk.getNeedsWardenReview());
    assert(unk.getDeadlineAt() == t0 + 4 * 3600); // Recalculated from t0, not overrideTime
    assert(unk.getUpdatedAt() == overrideTime);

    // Reject priority update earlier than last modification (overrideTime)
    assert(!unk.setPriority("P1", "Backdated update", overrideTime - 1));
    assert(unk.getPriority() == "P2");

    // Reject blank reason and invalid priority value
    assert(!unk.setPriority("P1", "   ", overrideTime + 10));
    assert(!unk.setPriority("P5", "Invalid priority", overrideTime + 10));

    // 6. Status transitions and timestamp ordering
    assert(!e1a.updateStatus("Assigned", "", t0 + 60));          // Removed status
    assert(!e1a.updateStatus("Resolved", "Quick fix", t0 + 60));  // Cannot skip In Progress
    assert(!e1a.updateStatus("In Progress", "", t0 - 1));         // Earlier than createdAt

    assert(e1a.updateStatus("In Progress", "", t0 + 600));
    assert(e1a.getStatus() == "In Progress" && e1a.getStartedAt() == t0 + 600);

    assert(!e1a.updateStatus("Resolved", "Fixed", t0 + 599));     // Earlier than updatedAt (t0 + 600)
    assert(!e1a.updateStatus("Pending", "", t0 + 700));           // No backwards transition
    assert(!e1a.updateStatus("Resolved", "   ", t0 + 1200));      // Resolution notes required

    assert(e1a.updateStatus("Resolved", "Replaced damaged socket", t0 + 1800));
    assert(e1a.getStatus() == "Resolved" && e1a.getResolvedAt() == t0 + 1800);
    assert(!e1a.isEscalated(t0 + 10000)); // Resolved stops escalating
    assert(!e1a.wasDeadlineMissed());     // 1800 <= 3600 (on time)

    // Cannot change priority or status after complaint is resolved
    assert(!e1a.setPriority("P3", "Post-resolution priority change", t0 + 2000));
    assert(e1a.getPriority() == "P1");
    assert(!e1a.updateStatus("In Progress", "", t0 + 2000));

    // Test resolved AFTER deadline preserves missed-deadline state while stopping escalation
    assert(e2.updateStatus("In Progress", "", t0 + 3600));
    assert(e2.updateStatus("Resolved", "Fixed main fuse", t0 + 5 * 3600));
    assert(!e2.isEscalated(t0 + 6 * 3600));
    assert(e2.wasDeadlineMissed());
    assert(e2.getOverdueSeconds(t0 + 6 * 3600) == 3600);

    std::cout << "ALL_FOUNDATION_TESTS_PASSED\n";
    return 0;
}
