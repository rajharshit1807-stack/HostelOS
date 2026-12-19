import { Link } from "react-router-dom";
import {
  ArrowRight,
  BedDouble,
  CalendarClock,
  MessageSquareWarning,
  Utensils,
} from "lucide-react";
import { Card } from "../../components/ui";
import { useAuth } from "../../context/AuthContext";

const studentShortcuts = [
  {
    to: "/student/rooms",
    title: "My Room & Transfers",
    description: "Check your current room assignment, available beds, or submit a room transfer request.",
    icon: BedDouble,
    available: true,
  },
  {
    to: "/student/complaints",
    title: "Maintenance Complaints",
    description: "Report electrical, plumbing, furniture, or cleaning issues and follow repair progress.",
    icon: MessageSquareWarning,
    available: true,
  },
  {
    to: "/student/mess",
    title: "Mess Menu & Preferences",
    description: "See weekly meals and manage meal opt-outs before daily cutoffs.",
    icon: Utensils,
    available: false,
  },
  {
    to: "/student/leaves",
    title: "Leave Requests",
    description: "Apply for hostel leave, update pending requests, or check Warden decisions.",
    icon: CalendarClock,
    available: false,
  },
];

export function StudentDashboardPage() {
  const { user, student } = useAuth();
  const firstName = user?.name?.split(" ")[0] ?? "Resident";

  return (
    <div className="space-y-6">
      <section className="flex flex-col gap-2 border-b border-[var(--border-subtle)] pb-5 sm:flex-row sm:items-end sm:justify-between">
        <div>
          <h2 className="text-2xl font-semibold text-[var(--text-heading)]">
            Welcome back, {firstName}
          </h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            {student
              ? `Roll No. ${student.rollNumber} • Student ID ${student.studentId}`
              : "Hostel Resident Portal"}
          </p>
        </div>
        <Link
          to="/student/profile"
          className="text-sm font-medium text-[var(--brand-primary)] hover:underline"
        >
          Manage profile & password
        </Link>
      </section>

      <div className="grid grid-cols-1 gap-6 lg:grid-cols-3">
        {/* Primary Resident Actions */}
        <Card className="lg:col-span-2 p-0 overflow-hidden">
          <div className="border-b border-[var(--border-subtle)] px-5 py-3.5">
            <h3 className="text-sm font-semibold text-[var(--text-heading)]">
              Hostel Services
            </h3>
            <p className="text-xs text-[var(--text-secondary)]">
              Room details, complaints, daily mess, and leave workflows will open here as they launch.
            </p>
          </div>
          <ul className="divide-y divide-[var(--border-subtle)]">
            {studentShortcuts.map((item) => {
              const Icon = item.icon;
              return (
                <li key={item.to}>
                  <Link
                    to={item.to}
                    className="flex items-center justify-between gap-4 px-5 py-4 hover:bg-[var(--bg-hover)]/60 transition-colors"
                  >
                    <div className="flex items-start gap-3.5 min-w-0">
                      <Icon
                        className="mt-0.5 h-4 w-4 shrink-0 text-[var(--brand-primary)]"
                        aria-hidden="true"
                      />
                      <div className="min-w-0">
                        <p className="text-sm font-medium text-[var(--text-heading)]">
                          {item.title}
                        </p>
                        <p className="mt-0.5 text-xs text-[var(--text-secondary)]">
                          {item.description}
                        </p>
                      </div>
                    </div>
                    <div
                      className={`flex shrink-0 items-center gap-2 text-xs ${
                        item.available
                          ? "font-medium text-[var(--brand-primary)]"
                          : "text-[var(--text-secondary)]"
                      }`}
                    >
                      <span>{item.available ? "Open" : "Coming soon"}</span>
                      <ArrowRight className="h-3.5 w-3.5" aria-hidden="true" />
                    </div>
                  </Link>
                </li>
              );
            })}
          </ul>
        </Card>

        {/* Compact Residence Overview */}
        <Card>
          <h3 className="text-sm font-semibold text-[var(--text-heading)]">
            Your Residence Summary
          </h3>
          <dl className="mt-4 divide-y divide-[var(--border-subtle)] text-sm">
            <div className="flex justify-between py-2.5 gap-3">
              <dt className="text-[var(--text-secondary)]">Account</dt>
              <dd className="font-medium text-[var(--status-success)]">
                {user?.approvalStatus ?? "Approved"}
              </dd>
            </div>
            <div className="flex justify-between py-2.5 gap-3">
              <dt className="text-[var(--text-secondary)]">Roll Number</dt>
              <dd className="font-mono text-[var(--text-primary)]">
                {student?.rollNumber ?? "—"}
              </dd>
            </div>
            <div className="flex justify-between py-2.5 gap-3">
              <dt className="text-[var(--text-secondary)]">Room Info</dt>
              <dd>
                <Link
                  to="/student/rooms"
                  className="text-xs font-medium text-[var(--brand-primary)] hover:underline"
                >
                  View room
                </Link>
              </dd>
            </div>
            <div className="flex justify-between py-2.5 gap-3">
              <dt className="text-[var(--text-secondary)]">Today&apos;s Mess</dt>
              <dd className="text-[var(--text-secondary)]">Coming soon</dd>
            </div>
          </dl>
        </Card>
      </div>
    </div>
  );
}

export function ModuleShellPage({
  title,
  description,
}: {
  title: string;
  description: string;
}) {
  return (
    <Card className="max-w-2xl">
      <h2 className="text-lg font-semibold text-[var(--text-heading)]">{title}</h2>
      <p className="mt-1.5 text-sm text-[var(--text-secondary)]">{description}</p>
      <div className="mt-5 rounded-lg border border-dashed border-[var(--border-subtle)] bg-[var(--bg-surface-muted)] px-4 py-6 text-sm text-[var(--text-secondary)]">
        Coming soon. This section will connect to your live hostel records once enabled.
      </div>
    </Card>
  );
}
