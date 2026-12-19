import { useEffect, useMemo, useState } from "react";
import { Link } from "react-router-dom";
import {
  ArrowRight,
  BedDouble,
  CalendarClock,
  MapPin,
  MessageSquareWarning,
  Utensils,
} from "lucide-react";
import { listComplaints } from "../../api/complaints";
import { listLeaves } from "../../api/leaves";
import { getMessMenu, getMyMealPreferences } from "../../api/mess";
import { getMyRoom } from "../../api/rooms";
import { Badge, Card } from "../../components/ui";
import { useAuth } from "../../context/AuthContext";
import type {
  LeaveRequestDto,
  MealDeadlineDto,
  MealPreferenceDto,
} from "../../types/api";
import {
  MEAL_TYPES,
  computeIstWallTimeToEpoch,
  formatDateDisplayIST,
  formatDateTimeIST,
  formatDeadlineLabel,
  formatTime12h,
  getTodayDateIST,
} from "../../utils/format";

const studentShortcuts = [
  {
    to: "/student/rooms",
    title: "My Room & Transfers",
    description: "Check your current room assignment, available beds, or submit a room transfer request.",
    icon: BedDouble,
    badge: "Open",
    available: true,
  },
  {
    to: "/student/complaints",
    title: "Maintenance Complaints",
    description: "Report electrical, plumbing, furniture, or cleaning issues and follow repair progress.",
    icon: MessageSquareWarning,
    badge: "Open",
    available: true,
  },
  {
    to: "/student/mess",
    title: "Mess Menu & Preferences",
    description: "See weekly meals and manage meal opt-outs before daily cutoffs.",
    icon: Utensils,
    badge: "Open",
    available: true,
  },
  {
    to: "/student/leaves",
    title: "Leave Requests",
    description: "Apply for hostel leave, update pending requests, or check Warden decisions.",
    icon: CalendarClock,
    badge: "Open",
    available: true,
  },
  {
    to: "/student/navigation",
    title: "Campus Navigation",
    description: "Find the shortest walking route between hostel blocks and campus locations.",
    icon: MapPin,
    badge: "Open",
    available: true,
  },
];

export function StudentDashboardPage() {
  const { user, student } = useAuth();
  const firstName = user?.name?.split(" ")[0] ?? "Resident";
  const todayIst = useMemo(() => getTodayDateIST(), []);

  const [roomLabel, setRoomLabel] = useState<string>("Loading...");
  const [openComplaints, setOpenComplaints] = useState<number | null>(null);
  const [deadlines, setDeadlines] = useState<MealDeadlineDto[]>([]);
  const [prefs, setPrefs] = useState<MealPreferenceDto[]>([]);
  const [leaves, setLeaves] = useState<LeaveRequestDto[]>([]);

  useEffect(() => {
    let active = true;
    Promise.all([
      getMyRoom().catch(() => null),
      listComplaints().catch(() => []),
      getMessMenu().catch(() => null),
      getMyMealPreferences().catch(() => []),
      listLeaves().catch(() => []),
    ]).then(([roomRes, cmpList, menuRes, prefList, leaveList]) => {
      if (!active) return;
      if (roomRes) {
        setRoomLabel(roomRes.hasRoom ? roomRes.roomDisplay : "Not allocated");
      } else {
        setRoomLabel("Unavailable");
      }
      setOpenComplaints(cmpList.filter((c) => c.status !== "Resolved").length);
      if (menuRes) setDeadlines(menuRes.deadlines);
      setPrefs(prefList);
      setLeaves(leaveList);
    });
    return () => {
      active = false;
    };
  }, []);

  const nowEpoch = Math.floor(Date.now() / 1000);
  const activeLeave = leaves.find(
    (l) => l.status === "Approved" && l.departureAt <= nowEpoch && nowEpoch < l.returnAt
  );
  const upcomingLeave = leaves.find(
    (l) => l.status === "Approved" && l.departureAt > nowEpoch
  );
  const pendingLeave = leaves.find((l) => l.status === "Pending");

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
              Manage your accommodation, maintenance tickets, daily meals, and leave applications.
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
                      <span>{item.badge}</span>
                      <ArrowRight className="h-3.5 w-3.5" aria-hidden="true" />
                    </div>
                  </Link>
                </li>
              );
            })}
          </ul>
        </Card>

        {/* Live Residence & Leave Summary */}
        <div className="space-y-4">
          <Card>
            <h3 className="text-sm font-semibold text-[var(--text-heading)]">
              Your Residence Summary
            </h3>
            <dl className="mt-3 divide-y divide-[var(--border-subtle)] text-sm">
              <div className="flex justify-between py-2.5 gap-3">
                <dt className="text-[var(--text-secondary)]">Account</dt>
                <dd className="font-medium text-[var(--status-success)]">
                  {user?.approvalStatus ?? "Approved"}
                </dd>
              </div>
              <div className="flex justify-between py-2.5 gap-3">
                <dt className="text-[var(--text-secondary)]">Room</dt>
                <dd className="font-medium text-[var(--text-heading)]">{roomLabel}</dd>
              </div>
              <div className="flex justify-between py-2.5 gap-3">
                <dt className="text-[var(--text-secondary)]">Open Complaints</dt>
                <dd>
                  <Link
                    to="/student/complaints"
                    className="font-medium text-[var(--brand-primary)] hover:underline"
                  >
                    {openComplaints === null ? "—" : openComplaints}
                  </Link>
                </dd>
              </div>
              <div className="flex justify-between py-2.5 gap-3">
                <dt className="text-[var(--text-secondary)]">Leave Status</dt>
                <dd className="text-right text-xs">
                  {activeLeave ? (
                    <Badge variant="info">Away till {formatDateTimeIST(activeLeave.returnAt)}</Badge>
                  ) : upcomingLeave ? (
                    <Badge variant="success">Approved {formatDateTimeIST(upcomingLeave.departureAt)}</Badge>
                  ) : pendingLeave ? (
                    <Badge variant="warning">Pending ({pendingLeave.leaveId})</Badge>
                  ) : (
                    <span className="text-[var(--text-secondary)]">No active leave</span>
                  )}
                </dd>
              </div>
            </dl>
          </Card>

          <Card>
            <div className="flex items-center justify-between gap-2">
              <h3 className="text-sm font-semibold text-[var(--text-heading)]">
                Today&apos;s Meals ({formatDateDisplayIST(todayIst)})
              </h3>
              <Link
                to="/student/mess"
                className="text-xs font-medium text-[var(--brand-primary)] hover:underline"
              >
                Manage
              </Link>
            </div>
            <ul className="mt-3 divide-y divide-[var(--border-subtle)] text-xs">
              {MEAL_TYPES.map((meal) => {
                const dl = deadlines.find((d) => d.meal === meal);
                const pref = prefs.find((p) => p.mealDate === todayIst && p.meal === meal);
                const svc = dl ? computeIstWallTimeToEpoch(todayIst, 0, dl.serviceTime) : 0;
                const onLeave =
                  activeLeave && svc > 0 && activeLeave.departureAt <= svc && svc < activeLeave.returnAt;
                const skipping = pref ? !pref.attending : false;
                return (
                  <li key={meal} className="flex items-center justify-between py-2 gap-2">
                    <div>
                      <p className="font-medium text-[var(--text-heading)]">
                        {meal}{dl ? ` • ${formatTime12h(dl.serviceTime)}` : ""}
                      </p>
                      {dl && (
                        <p className="text-[var(--text-secondary)]">
                          Cutoff: {formatDeadlineLabel(dl.dayOffset, dl.cutoffTime)}
                        </p>
                      )}
                    </div>
                    <Badge variant={onLeave ? "info" : skipping ? "warning" : "success"}>
                      {onLeave ? "On leave" : skipping ? "Skipping" : "Attending"}
                    </Badge>
                  </li>
                );
              })}
            </ul>
          </Card>
        </div>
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
