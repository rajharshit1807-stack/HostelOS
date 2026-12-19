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

    Complaint cMissingId("", "STU-101", "B-204", "Electrical", "Faulty tubelight", "Tube light flickers", t0);
    assert(!cMissingId.isValid());

    Complaint cMissingDesc("CMP-1000", "STU-101", "B-204", "Electrical", "Faulty tubelight", "   ", t0);
    assert(!cMissingDesc.isValid());

    Complaint cMissingIssue("CMP-1000", "STU-101", "B-204", "Electrical", "", "Tube light flickers", t0);
    assert(!cMissingIssue.isValid());

    Complaint cBadCat("CMP-1000", "STU-101", "B-204", "Internet", "WiFi down", "No connection", t0);
    assert(!cBadCat.isValid());

    Complaint cBadTimestampZero("CMP-1000", "STU-101", "B-204", "Electrical", "Faulty tubelight", "Flickers", 0);
    assert(!cBadTimestampZero.isValid());

    Complaint cBadTimestampNeg("CMP-1000", "STU-101", "B-204", "Electrical", "Faulty tubelight", "Flickers", -100);
    assert(!cBadTimestampNeg.isValid());

    // 3. Rule-based priority & automatic safety hazard assignment
    Complaint e1a("CMP-1001", "STU-101", "B-204", "Electrical", "Short circuit", "Sparks in socket", t0);
    Complaint e1b("CMP-1002", "STU-101", "B-204", "Electrical", "Exposed live wire", "Bare wire near bed", t0);
    Complaint e2("CMP-1003", "STU-101", "B-204", "Electrical", "Complete room power failure", "No electricity", t0);
    Complaint e3("CMP-1004", "STU-101", "B-204", "Electrical", "Faulty tubelight", "Tubelight dead", t0);
    assert(e1a.isValid() && e1a.getPriority() == "P1" && e1a.isSafetyHazard() && !e1a.getNeedsWardenReview());
    assert(e1b.isValid() && e1b.getPriority() == "P1" && e1b.isSafetyHazard() && !e1b.getNeedsWardenReview());
    assert(e2.isValid() && e2.getPriority() == "P2" && !e2.isSafetyHazard());
    assert(e3.isValid() && e3.getPriority() == "P3" && !e3.isSafetyHazard());

    Complaint p1("CMP-1005", "STU-101", "B-204", "Plumbing", "Severe flooding", "Water entering room", t0);
    Complaint p2a("CMP-1006", "STU-101", "B-204", "Plumbing", "Water supply unavailable", "No water in taps", t0);
    Complaint p2b("CMP-1007", "STU-101", "B-204", "Plumbing", "Overflowing toilet", "Toilet overflowing", t0);
    Complaint p3("CMP-1008", "STU-101", "B-204", "Plumbing", "Leaking tap", "Washbasin tap drips", t0);
    assert(p1.getPriority() == "P1" && p1.isSafetyHazard());
    assert(p2a.getPriority() == "P2" && !p2a.getNeedsWardenReview());
    assert(p2b.getPriority() == "P2" && !p2b.getNeedsWardenReview());
    assert(p3.getPriority() == "P3");

    Complaint f2a("CMP-1009", "STU-101", "B-204", "Furniture", "Broken bed", "Bed frame broken", t0);
    Complaint f2b("CMP-1010", "STU-101", "B-204", "Furniture", "Unsafe or unstable bed", "Top bunk wobbling", t0);
    Complaint f2c("CMP-1011", "STU-101", "B-204", "Furniture", "Collapsed bed", "Bed slat collapsed", t0);
    Complaint f2d("CMP-1012", "STU-101", "B-204", "Furniture", "Broken room door", "Door off hinges", t0);
    Complaint f2e("CMP-1013", "STU-101", "B-204", "Furniture", "Faulty door lock", "Lock jammed open", t0);
    Complaint f3a("CMP-1015", "STU-101", "B-204", "Furniture", "Damaged mattress", "Torn springs", t0);
    Complaint f3b("CMP-1016", "STU-101", "B-204", "Furniture", "Broken study table", "Table leg broken", t0);
    Complaint f3c("CMP-1017", "STU-101", "B-204", "Furniture", "Broken chair", "Backrest snapped", t0);
    Complaint f3d("CMP-1018", "STU-101", "B-204", "Furniture", "Damaged door handle", "Handle loose", t0);
    Complaint f3e("CMP-1019", "STU-101", "B-204", "Furniture", "Broken cupboard or wardrobe", "Door panel split", t0);
    Complaint f3f("CMP-1020", "STU-101", "B-204", "Furniture", "Damaged cupboard lock", "Key won't turn", t0);
    Complaint f3g("CMP-1021", "STU-101", "B-204", "Furniture", "Termite infestation in furniture", "Termites inside wardrobe", t0);
    Complaint f4a("CMP-1022", "STU-101", "B-204", "Furniture", "Broken drawer", "Drawer base cracked", t0);
    Complaint f4b("CMP-1023", "STU-101", "B-204", "Furniture", "Jammed drawer", "Drawer stuck", t0);
    Complaint f4c("CMP-1024", "STU-101", "B-204", "Furniture", "Loose drawer handle", "Handle screw loose", t0);
    Complaint f4d("CMP-1025", "STU-101", "B-204", "Furniture", "Damaged shelves", "Shelf sagging", t0);
    Complaint f4e("CMP-1026", "STU-101", "B-204", "Furniture", "Broken cupboard hinges", "Lower hinge detached", t0);
    Complaint fOther("CMP-1027", "STU-101", "B-204", "Furniture", "Other furniture issue", "Curtain rod loose", t0);
    assert(f2a.getPriority() == "P2" && f2b.getPriority() == "P2" && f2c.getPriority() == "P2");
    assert(f2d.getPriority() == "P2" && f2e.getPriority() == "P2");
    assert(f3a.getPriority() == "P3" && f3b.getPriority() == "P3" && f3c.getPriority() == "P3");
    assert(f3d.getPriority() == "P3" && f3e.getPriority() == "P3" && f3f.getPriority() == "P3" && f3g.getPriority() == "P3");
    assert(f4a.getPriority() == "P4" && f4b.getPriority() == "P4" && f4c.getPriority() == "P4" && f4d.getPriority() == "P4" && f4e.getPriority() == "P4");
    assert(fOther.getPriority() == "P3" && fOther.getNeedsWardenReview());

    // Removed Hazardous waste issue must be rejected for new complaints
    Complaint clRemoved("CMP-1028", "STU-101", "B-204", "Cleaning", "Hazardous waste", "Removed category option", t0);
    assert(!clRemoved.isValid());

    Complaint cl3a("CMP-1029", "STU-101", "B-204", "Cleaning", "Dirty bathroom", "Washroom needs deep clean", t0);
    Complaint cl3b("CMP-1030", "STU-101", "B-204", "Cleaning", "Unpleasant odour", "Drain smell in room", t0);
    Complaint cl3c("CMP-1031", "STU-101", "B-204", "Cleaning", "Pest or insect infestation", "Ants near windowsill", t0);
    Complaint cl4a("CMP-1032", "STU-101", "B-204", "Cleaning", "Unclean common area", "Corridor dusty", t0);
    Complaint cl4b("CMP-1033", "STU-101", "B-204", "Cleaning", "Overflowing dustbin", "Corridor bin full", t0);
    Complaint cl4c("CMP-1034", "STU-101", "B-204", "Cleaning", "Garbage not collected", "Morning collection missed", t0);
    Complaint cl4("CMP-1035", "STU-101", "B-204", "Cleaning", "Routine room cleaning", "Sweeping needed", t0);
    Complaint clOther("CMP-1036", "STU-101", "B-204", "Cleaning", "Other cleaning issue", "Window sill stain", t0);
    assert(cl3a.getPriority() == "P3" && cl3b.getPriority() == "P3" && cl3c.getPriority() == "P3");
    assert(cl4a.getPriority() == "P4" && cl4b.getPriority() == "P4" && cl4c.getPriority() == "P4" && cl4.getPriority() == "P4");
    assert(clOther.getPriority() == "P3" && clOther.getNeedsWardenReview());

    // Unknown issue -> provisional P3 + warden review flag; Warden can elevate genuine emergency to P1
    Complaint unk("CMP-1016", "STU-101", "B-204", "Electrical", "Other", "Buzzing from switchboard", t0);
    assert(unk.isValid() && unk.getPriority() == "P3" && unk.getNeedsWardenReview() && !unk.isSafetyHazard());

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

    // 5. Priority override guards: rule safety hazards stay P1, explicit reason required, valid timestamps
    assert(!p1.setPriority("P2", "Trying to downgrade hazard", t0 + 100));
    assert(p1.getPriority() == "P1");
    assert(p1.setPriority("P1", "Confirmed immediate hazard", t0 + 100));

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
