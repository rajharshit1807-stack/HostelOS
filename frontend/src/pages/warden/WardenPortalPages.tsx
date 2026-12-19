import { useEffect, useMemo, useState } from "react";
import { Link } from "react-router-dom";
import {
  ArrowRight,
  BarChart3,
  Building2,
  CalendarClock,
  ClipboardList,
  MapPin,
  Users,
  Utensils,
} from "lucide-react";
import { getHostelOverviewReport } from "../../api/analytics";
import { getPrioritizedComplaints } from "../../api/complaints";
import { listLeaves } from "../../api/leaves";
import { getMealDemand } from "../../api/mess";
import { listStudents } from "../../api/users";
import { Badge, Card } from "../../components/ui";
import { useAuth } from "../../context/AuthContext";
import type { HostelOverviewDto, MealDemandSummaryDto } from "../../types/api";
import { MEAL_TYPES, formatDateDisplayIST, getTodayDateIST } from "../../utils/format";

const residentSections = [
  {
    to: "/warden/users",
    title: "Students & Accounts",
    description: "Approve new student registrations, check user activity, and add Warden accounts.",
    icon: Users,
    available: true,
  },
  {
    to: "/warden/rooms",
    title: "Rooms & Transfers",
    description: "Set up blocks and room capacities, allocate beds, and decide transfer requests.",
    icon: Building2,
    available: true,
  },
  {
    to: "/warden/leaves",
    title: "Leave Applications",
    description: "Review pending leave applications in FIFO submission order and view scheduled absences.",
    icon: CalendarClock,
    available: true,
  },
];

const operationsSections = [
  {
    to: "/warden/complaints",
    title: "Complaints Queue",
    description: "Handle urgent safety issues and prioritised repair tickets, update statuses, or undo changes.",
    icon: ClipboardList,
    available: true,
  },
  {
    to: "/warden/mess",
    title: "Mess Operations",
    description: "Edit weekly menus, set meal opt-out cutoffs, and view expected meals.",
    icon: Utensils,
    available: true,
  },
  {
    to: "/warden/routes",
    title: "Campus Routes",
    description: "Maintain campus locations and find the shortest walking route between buildings.",
    icon: MapPin,
    available: true,
  },
  {
    to: "/warden/analytics",
    title: "Analytics & Reports",
    description: "Review hostel occupancy, complaints, expected meal demand, leave counts, and download CSV reports.",
    icon: BarChart3,
    available: true,
  },
];

function SectionGroup({
  heading,
  items,
}: {
  heading: string;
  items: typeof residentSections;
}) {
  return (
    <Card className="p-0 overflow-hidden">
      <div className="border-b border-[var(--border-subtle)] px-5 py-3">
        <h3 className="text-sm font-semibold text-[var(--text-heading)]">{heading}</h3>
      </div>
      <ul className="divide-y divide-[var(--border-subtle)]">
        {items.map((item) => {
          const Icon = item.icon;
          return (
            <li key={item.to}>
              <Link
                to={item.to}
                className="flex items-center justify-between gap-4 px-5 py-3.5 hover:bg-[var(--bg-hover)]/60 transition-colors"
              >
                <div className="flex items-start gap-3 min-w-0">
                  <Icon
                    className="mt-0.5 h-4 w-4 shrink-0 text-[var(--brand-primary)]"
                    aria-hidden="true"
                  />
                  <div className="min-w-0">
                    <p className="text-sm font-medium text-[var(--text-heading)]">{item.title}</p>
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
  );
}

export function WardenOverviewPage() {
  const { user } = useAuth();
  const todayIst = useMemo(() => getTodayDateIST(), []);

  const [pendingStudents, setPendingStudents] = useState<number | null>(null);
  const [activeComplaints, setActiveComplaints] = useState<number | null>(null);
  const [pendingLeaves, setPendingLeaves] = useState<number | null>(null);
  const [activeLeaves, setActiveLeaves] = useState<number | null>(null);
  const [overview, setOverview] = useState<HostelOverviewDto | null>(null);
  const [todayDemands, setTodayDemands] = useState<MealDemandSummaryDto[]>([]);

  useEffect(() => {
    let active = true;
    Promise.all([
      listStudents("pending").catch(() => null),
      getPrioritizedComplaints().catch(() => null),
      listLeaves({ scope: "pending" }).catch(() => null),
      listLeaves({ scope: "active" }).catch(() => null),
      getHostelOverviewReport().catch(() => null),
      Promise.all(MEAL_TYPES.map((m) => getMealDemand(todayIst, m))).catch(() => []),
    ]).then(([stuPending, cmpPrio, lvPending, lvActive, ovRes, mealRes]) => {
      if (!active) return;
      if (stuPending) setPendingStudents(stuPending.length);
      if (cmpPrio) setActiveComplaints(cmpPrio.pending.length + cmpPrio.inProgress.length);
      if (lvPending) setPendingLeaves(lvPending.length);
      if (lvActive) setActiveLeaves(lvActive.length);
      if (ovRes) setOverview(ovRes);
      setTodayDemands(mealRes);
    });
    return () => {
      active = false;
    };
  }, [todayIst]);

  return (
    <div className="space-y-6">
      <section className="flex flex-col gap-2 border-b border-[var(--border-subtle)] pb-5 sm:flex-row sm:items-end sm:justify-between">
        <div>
          <h2 className="text-2xl font-semibold text-[var(--text-heading)]">
            Hostel Office — {user?.name ?? "Warden"}
          </h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Warden ID {user?.userId ?? "—"} • Account {user?.active ? "Active" : "Inactive"}
          </p>
        </div>
        <Link
          to="/warden/profile"
          className="text-sm font-medium text-[var(--brand-primary)] hover:underline"
        >
          Account & password
        </Link>
      </section>

      {/* Live Operational Snapshot */}
      <section className="grid grid-cols-2 divide-y sm:grid-cols-5 sm:divide-x sm:divide-y-0 divide-[var(--border-subtle)] rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)]">
        <Link to="/warden/users" className="px-4 py-3 hover:bg-[var(--bg-hover)]/60">
          <p className="text-xs text-[var(--text-secondary)]">Pending Registrations</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {pendingStudents ?? "—"}
          </p>
        </Link>
        <Link to="/warden/complaints" className="px-4 py-3 hover:bg-[var(--bg-hover)]/60">
          <p className="text-xs text-[var(--text-secondary)]">Active Complaints</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {activeComplaints ?? "—"}
          </p>
        </Link>
        <Link to="/warden/leaves" className="px-4 py-3 hover:bg-[var(--bg-hover)]/60">
          <p className="text-xs text-[var(--text-secondary)]">Pending Leave Requests</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {pendingLeaves ?? "—"}
          </p>
        </Link>
        <Link to="/warden/leaves" className="px-4 py-3 hover:bg-[var(--bg-hover)]/60">
          <p className="text-xs text-[var(--text-secondary)]">Currently on Approved Leave</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {activeLeaves ?? "—"}
          </p>
        </Link>
        <Link to="/warden/analytics" className="col-span-2 sm:col-span-1 px-4 py-3 hover:bg-[var(--bg-hover)]/60">
          <p className="text-xs text-[var(--text-secondary)]">Bed Occupancy</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {overview ? overview.occupancyRateDisplay : "—"}
          </p>
          {overview && (
            <p className="text-[11px] text-[var(--text-secondary)]">
              {overview.occupiedBeds}/{overview.totalActiveBedCapacity} beds • View reports
            </p>
          )}
        </Link>
      </section>

      {/* Today's Planned Meal Demand Snapshot */}
      {todayDemands.length > 0 && (
        <Card className="p-4">
          <div className="flex flex-wrap items-center justify-between gap-2 pb-3 border-b border-[var(--border-subtle)]">
            <div>
              <h3 className="text-sm font-semibold text-[var(--text-heading)]">
                Today&apos;s Expected Meals ({formatDateDisplayIST(todayIst)})
              </h3>
              <p className="text-xs text-[var(--text-secondary)]">
                Estimates for meal planning rather than actual consumption.
              </p>
            </div>
            <Link
              to="/warden/mess"
              className="text-xs font-medium text-[var(--brand-primary)] hover:underline"
            >
              Open Mess Operations
            </Link>
          </div>
          <div className="mt-3 grid grid-cols-1 gap-3 sm:grid-cols-3 text-sm">
            {todayDemands.map((d) => (
              <div
                key={d.meal}
                className="flex items-center justify-between rounded-lg bg-[var(--bg-surface-muted)] px-3.5 py-2.5"
              >
                <div>
                  <p className="font-medium text-[var(--text-heading)]">{d.meal}</p>
                  <p className="text-xs text-[var(--text-secondary)]">
                    {d.totalExcluded} not attending of {d.eligibleResidents}
                  </p>
                </div>
                <div className="text-right">
                  <p className="text-base font-semibold text-[var(--text-heading)]">
                    {d.enabled ? d.expectedCount : "Off"}
                  </p>
                  <Badge variant={!d.enabled ? "neutral" : d.finalized ? "success" : "info"}>
                    {!d.enabled ? "Disabled" : d.finalized ? "Finalized" : "Estimate"}
                  </Badge>
                </div>
              </div>
            ))}
          </div>
        </Card>
      )}

      <div className="grid grid-cols-1 gap-6 lg:grid-cols-2">
        <SectionGroup heading="Residents & Accommodation" items={residentSections} />
        <SectionGroup heading="Daily Hostel Operations" items={operationsSections} />
      </div>
    </div>
  );
}
