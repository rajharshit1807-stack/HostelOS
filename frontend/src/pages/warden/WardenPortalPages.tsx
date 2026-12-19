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
import { Card } from "../../components/ui";
import { useAuth } from "../../context/AuthContext";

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
    description: "Review pending leave applications in submission order and view scheduled absences.",
    icon: CalendarClock,
    available: false,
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
    description: "Edit weekly menus, set meal opt-out cutoffs, and view planned meal demand.",
    icon: Utensils,
    available: false,
  },
  {
    to: "/warden/routes",
    title: "Campus Routes",
    description: "Maintain campus locations and find the shortest maintenance walking route.",
    icon: MapPin,
    available: false,
  },
  {
    to: "/warden/analytics",
    title: "Reports & CSV Exports",
    description: "Review complaint resolution, room occupancy, mess demand, leave stats, and export CSVs.",
    icon: BarChart3,
    available: false,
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
          Account & password settings
        </Link>
      </section>

      <div className="grid grid-cols-1 gap-6 lg:grid-cols-2">
        <SectionGroup heading="Residents & Accommodation" items={residentSections} />
        <SectionGroup heading="Daily Hostel Operations" items={operationsSections} />
      </div>
    </div>
  );
}
