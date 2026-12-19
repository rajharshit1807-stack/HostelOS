import { useEffect, useState, type ReactNode } from "react";
import { NavLink, useLocation, useNavigate } from "react-router-dom";
import {
  BarChart3,
  BedDouble,
  Building2,
  CalendarClock,
  ChevronLeft,
  ChevronRight,
  ClipboardList,
  LayoutDashboard,
  LogOut,
  MapPin,
  Menu,
  MessageSquareWarning,
  UserCircle,
  Users,
  Utensils,
  X,
} from "lucide-react";
import { ConfirmationDialog, HostelLogo, ThemeToggle } from "../ui";
import { useAuth } from "../../context/AuthContext";
import { useToast } from "../../context/ToastContext";

interface NavItem {
  to: string;
  label: string;
  icon: typeof LayoutDashboard;
}

const studentNav: NavItem[] = [
  { to: "/student/dashboard", label: "Dashboard", icon: LayoutDashboard },
  { to: "/student/complaints", label: "Complaints", icon: MessageSquareWarning },
  { to: "/student/rooms", label: "My Room & Transfers", icon: BedDouble },
  { to: "/student/mess", label: "Mess Preferences", icon: Utensils },
  { to: "/student/leaves", label: "Leave Requests", icon: CalendarClock },
  { to: "/student/navigation", label: "Campus Navigation", icon: MapPin },
  { to: "/student/profile", label: "Profile", icon: UserCircle },
];

const wardenNav: NavItem[] = [
  { to: "/warden/overview", label: "Overview", icon: LayoutDashboard },
  { to: "/warden/users", label: "Students & Users", icon: Users },
  { to: "/warden/complaints", label: "Complaints Queue", icon: ClipboardList },
  { to: "/warden/rooms", label: "Rooms & Transfers", icon: Building2 },
  { to: "/warden/mess", label: "Mess Operations", icon: Utensils },
  { to: "/warden/leaves", label: "Leave Review", icon: CalendarClock },
  { to: "/warden/routes", label: "Campus Routes", icon: MapPin },
  { to: "/warden/analytics", label: "Analytics & Reports", icon: BarChart3 },
  { to: "/warden/profile", label: "Profile", icon: UserCircle },
];

export function AppShell({ children }: { children: ReactNode }) {
  const { user, student, signOut } = useAuth();
  const { showToast } = useToast();
  const navigate = useNavigate();
  const location = useLocation();

  const [collapsed, setCollapsed] = useState(false);
  const [mobileOpen, setMobileOpen] = useState(false);
  const [logoutOpen, setLogoutOpen] = useState(false);
  const [loggingOut, setLoggingOut] = useState(false);

  const isWarden = user?.role === "Warden";
  const navItems = isWarden ? wardenNav : studentNav;
  const activeItem = navItems.find((n) => location.pathname === n.to);

  useEffect(() => {
    setMobileOpen(false);
  }, [location.pathname]);

  useEffect(() => {
    if (!mobileOpen) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === "Escape") setMobileOpen(false);
    };
    window.addEventListener("keydown", onKey);
    return () => window.removeEventListener("keydown", onKey);
  }, [mobileOpen]);

  const handleConfirmLogout = async () => {
    setLoggingOut(true);
    try {
      await signOut();
      showToast("Signed out of HostelOS.", "info");
      navigate("/login", { replace: true });
    } finally {
      setLoggingOut(false);
      setLogoutOpen(false);
    }
  };

  const renderNavLinks = (isCollapsed: boolean) => (
    <nav aria-label="Portal navigation" className="flex-1 space-y-1 px-2.5 py-4 overflow-y-auto">
      {navItems.map((item) => {
        const Icon = item.icon;
        return (
          <NavLink
            key={item.to}
            to={item.to}
            title={isCollapsed ? item.label : undefined}
            className={({ isActive }) =>
              `flex items-center gap-3 rounded-lg px-3 py-2 text-sm font-medium transition-colors ${
                isActive
                  ? "bg-[var(--brand-primary)] text-white"
                  : "text-[var(--sidebar-text)] hover:bg-[var(--sidebar-surface)] hover:text-[var(--sidebar-text-active)]"
              } ${isCollapsed ? "justify-center px-2" : ""}`
            }
          >
            <Icon className="h-4 w-4 shrink-0" aria-hidden="true" />
            {!isCollapsed && <span className="truncate">{item.label}</span>}
          </NavLink>
        );
      })}
    </nav>
  );

  return (
    <div className="flex min-h-screen bg-[var(--bg-app)] text-[var(--text-primary)]">
      {/* Desktop Sidebar */}
      <aside
        className={`hidden md:flex md:flex-col md:shrink-0 md:sticky md:top-0 md:h-screen border-r border-[var(--sidebar-border)] bg-[var(--sidebar-bg)] transition-all duration-200 ${
          collapsed ? "md:w-[68px]" : "md:w-64"
        }`}
      >
        <div className="flex h-15 items-center justify-between border-b border-[var(--sidebar-border)] px-3.5">
          {!collapsed && (
            <div className="flex items-center gap-2.5 min-w-0">
              <HostelLogo size={30} />
              <div className="min-w-0">
                <p className="truncate text-sm font-semibold text-[var(--sidebar-text-active)]">
                  HostelOS
                </p>
                <p className="truncate text-[11px] text-[var(--sidebar-text)]">
                  {isWarden ? "Warden Office" : "Resident Portal"}
                </p>
              </div>
            </div>
          )}
          <button
            type="button"
            onClick={() => setCollapsed((c) => !c)}
            aria-label={collapsed ? "Expand sidebar" : "Collapse sidebar"}
            className="rounded-md p-1.5 text-[var(--sidebar-text)] hover:bg-[var(--sidebar-surface)] hover:text-[var(--sidebar-text-active)] cursor-pointer mx-auto md:mx-0"
          >
            {collapsed ? <ChevronRight className="h-4 w-4" /> : <ChevronLeft className="h-4 w-4" />}
          </button>
        </div>

        {renderNavLinks(collapsed)}

        <div className="border-t border-[var(--sidebar-border)] p-3">
          {!collapsed && user && (
            <div className="mb-2.5 rounded-lg bg-[var(--sidebar-surface)] px-3 py-2">
              <p className="truncate text-xs font-semibold text-[var(--sidebar-text-active)]">
                {user.name}
              </p>
              <p className="truncate text-[11px] text-[var(--sidebar-text)]">
                {student ? `${student.studentId} • ${student.rollNumber}` : user.userId}
              </p>
            </div>
          )}
          <button
            type="button"
            onClick={() => setLogoutOpen(true)}
            title="Sign out"
            className={`flex w-full items-center gap-2.5 rounded-lg px-3 py-2 text-sm font-medium text-[var(--sidebar-text)] hover:bg-[var(--sidebar-surface)] hover:text-[var(--sidebar-text-active)] cursor-pointer ${
              collapsed ? "justify-center px-2" : ""
            }`}
          >
            <LogOut className="h-4 w-4 shrink-0" aria-hidden="true" />
            {!collapsed && <span>Sign out</span>}
          </button>
        </div>
      </aside>

      {/* Mobile Drawer */}
      {mobileOpen && (
        <div
          className="fixed inset-0 z-40 flex md:hidden"
          role="dialog"
          aria-modal="true"
          aria-label="Mobile navigation"
        >
          <div
            className="fixed inset-0 bg-black/60"
            onClick={() => setMobileOpen(false)}
          />
          <aside className="relative z-10 flex w-68 max-w-[80vw] flex-col border-r border-[var(--sidebar-border)] bg-[var(--sidebar-bg)]">
            <div className="flex h-15 items-center justify-between border-b border-[var(--sidebar-border)] px-4">
              <div className="flex items-center gap-2.5">
                <HostelLogo size={30} />
                <span className="text-sm font-semibold text-[var(--sidebar-text-active)]">
                  HostelOS
                </span>
              </div>
              <button
                type="button"
                aria-label="Close navigation menu"
                onClick={() => setMobileOpen(false)}
                className="rounded-md p-1.5 text-[var(--sidebar-text)] hover:bg-[var(--sidebar-surface)] cursor-pointer"
              >
                <X className="h-4 w-4" />
              </button>
            </div>
            {renderNavLinks(false)}
            <div className="border-t border-[var(--sidebar-border)] p-3">
              <button
                type="button"
                onClick={() => {
                  setMobileOpen(false);
                  setLogoutOpen(true);
                }}
                className="flex w-full items-center gap-2.5 rounded-lg px-3 py-2 text-sm font-medium text-[var(--sidebar-text)] hover:bg-[var(--sidebar-surface)] cursor-pointer"
              >
                <LogOut className="h-4 w-4" aria-hidden="true" />
                <span>Sign out</span>
              </button>
            </div>
          </aside>
        </div>
      )}

      {/* Workspace Area */}
      <div className="flex min-w-0 flex-1 flex-col">
        <header className="sticky top-0 z-20 flex h-15 items-center justify-between gap-4 border-b border-[var(--border-subtle)] bg-[var(--bg-surface)] px-4 sm:px-6">
          <div className="flex items-center gap-3 min-w-0">
            <button
              type="button"
              aria-label="Open navigation menu"
              onClick={() => setMobileOpen(true)}
              className="rounded-md p-1.5 text-[var(--text-secondary)] hover:bg-[var(--bg-hover)] md:hidden cursor-pointer"
            >
              <Menu className="h-5 w-5" />
            </button>
            <h1 className="truncate text-base font-semibold text-[var(--text-heading)]">
              {activeItem?.label ?? "HostelOS"}
            </h1>
            {user && (
              <span className="hidden text-xs text-[var(--text-secondary)] sm:inline">
                • {user.role}
              </span>
            )}
          </div>

          <div className="flex items-center gap-2.5">
            <ThemeToggle />
            <NavLink
              to={isWarden ? "/warden/profile" : "/student/profile"}
              className="hidden sm:inline-flex items-center gap-2 rounded-lg border border-[var(--border-subtle)] px-3 py-1.5 text-xs font-medium text-[var(--text-primary)] hover:bg-[var(--bg-hover)]"
            >
              <UserCircle className="h-4 w-4 text-[var(--text-secondary)]" aria-hidden="true" />
              <span className="max-w-[140px] truncate">{user?.name}</span>
            </NavLink>
            <button
              type="button"
              onClick={() => setLogoutOpen(true)}
              aria-label="Sign out"
              className="inline-flex items-center gap-1.5 rounded-lg border border-[var(--border-subtle)] px-2.5 py-1.5 text-xs font-medium text-[var(--text-secondary)] hover:bg-[var(--bg-hover)] hover:text-[var(--text-primary)] cursor-pointer sm:hidden"
            >
              <LogOut className="h-4 w-4" aria-hidden="true" />
            </button>
          </div>
        </header>

        <main className="flex-1 p-4 sm:p-6">
          <div className="mx-auto max-w-6xl">{children}</div>
        </main>
      </div>

      <ConfirmationDialog
        open={logoutOpen}
        title="Sign out of HostelOS?"
        message="Your current browser session will be ended and you will need to sign in again."
        confirmLabel="Sign out"
        onConfirm={() => void handleConfirmLogout()}
        onCancel={() => setLogoutOpen(false)}
        loading={loggingOut}
      />
    </div>
  );
}
