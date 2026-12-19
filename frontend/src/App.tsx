import type { ReactNode } from "react";
import { BrowserRouter, Navigate, Route, Routes } from "react-router-dom";
import { AppShell } from "./components/layout/AppShell";
import { LoadingIndicator } from "./components/ui";
import { AuthProvider, useAuth } from "./context/AuthContext";
import { ThemeProvider } from "./context/ThemeContext";
import { ToastProvider } from "./context/ToastContext";
import { LoginPage } from "./pages/auth/LoginPage";
import { ProfilePage } from "./pages/auth/ProfilePage";
import { RegisterPage } from "./pages/auth/RegisterPage";
import {
  BackendUnavailablePage,
  NotFoundPage,
  RegistrationPendingPage,
} from "./pages/auth/StatusPages";
import { ModuleShellPage, StudentDashboardPage } from "./pages/student/StudentPortalPages";
import { StudentComplaintsPage } from "./pages/student/StudentComplaintsPage";
import { StudentRoomPage } from "./pages/student/StudentRoomPage";
import { WardenComplaintsPage } from "./pages/warden/WardenComplaintsPage";
import { WardenOverviewPage } from "./pages/warden/WardenPortalPages";
import { WardenRoomsPage } from "./pages/warden/WardenRoomsPage";
import { WardenUsersPage } from "./pages/warden/WardenUsersPage";
import { homeRouteForRole, ProtectedRoute, PublicOnlyRoute } from "./routes/ProtectedRoute";
import type { UserRole } from "./types/api";

function RootRedirect() {
  const { status, user } = useAuth();
  if (status === "loading") {
    return <LoadingIndicator fullScreen label="Starting HostelOS..." />;
  }
  if (status === "unavailable") {
    return <BackendUnavailablePage />;
  }
  if (status === "authenticated" && user) {
    return <Navigate to={homeRouteForRole(user.role)} replace />;
  }
  return <Navigate to="/login" replace />;
}

function RoleShell({ role, children }: { role: UserRole; children: ReactNode }) {
  return (
    <ProtectedRoute allowedRoles={[role]}>
      <AppShell>{children}</AppShell>
    </ProtectedRoute>
  );
}

export function App() {
  return (
    <ThemeProvider>
      <ToastProvider>
        <AuthProvider>
          <BrowserRouter>
            <Routes>
              <Route path="/" element={<RootRedirect />} />
              <Route
                path="/login"
                element={
                  <PublicOnlyRoute>
                    <LoginPage />
                  </PublicOnlyRoute>
                }
              />
              <Route
                path="/register"
                element={
                  <PublicOnlyRoute>
                    <RegisterPage />
                  </PublicOnlyRoute>
                }
              />
              <Route path="/register/pending" element={<RegistrationPendingPage />} />

              {/* Student Portal Routes */}
              <Route
                path="/student/dashboard"
                element={
                  <RoleShell role="Student">
                    <StudentDashboardPage />
                  </RoleShell>
                }
              />
              <Route
                path="/student/complaints"
                element={
                  <RoleShell role="Student">
                    <StudentComplaintsPage />
                  </RoleShell>
                }
              />
              <Route
                path="/student/rooms"
                element={
                  <RoleShell role="Student">
                    <StudentRoomPage />
                  </RoleShell>
                }
              />
              <Route
                path="/student/mess"
                element={
                  <RoleShell role="Student">
                    <ModuleShellPage
                      title="Mess Preferences"
                      description="Check weekly hostel menus, cutoff times, and opt out of upcoming meals."
                    />
                  </RoleShell>
                }
              />
              <Route
                path="/student/leaves"
                element={
                  <RoleShell role="Student">
                    <ModuleShellPage
                      title="Leave Requests"
                      description="Apply for hostel leave, update pending requests, and track approvals."
                    />
                  </RoleShell>
                }
              />
              <Route
                path="/student/profile"
                element={
                  <RoleShell role="Student">
                    <ProfilePage />
                  </RoleShell>
                }
              />

              {/* Warden Portal Routes */}
              <Route
                path="/warden/overview"
                element={
                  <RoleShell role="Warden">
                    <WardenOverviewPage />
                  </RoleShell>
                }
              />
              <Route
                path="/warden/users"
                element={
                  <RoleShell role="Warden">
                    <WardenUsersPage />
                  </RoleShell>
                }
              />
              <Route
                path="/warden/complaints"
                element={
                  <RoleShell role="Warden">
                    <WardenComplaintsPage />
                  </RoleShell>
                }
              />
              <Route
                path="/warden/rooms"
                element={
                  <RoleShell role="Warden">
                    <WardenRoomsPage />
                  </RoleShell>
                }
              />
              <Route
                path="/warden/mess"
                element={
                  <RoleShell role="Warden">
                    <ModuleShellPage
                      title="Mess Operations"
                      description="Manage weekly menus, set meal opt-out cutoffs, and view planned meal demand."
                    />
                  </RoleShell>
                }
              />
              <Route
                path="/warden/leaves"
                element={
                  <RoleShell role="Warden">
                    <ModuleShellPage
                      title="Leave Review"
                      description="Review pending student leave requests in submission order and view active leaves."
                    />
                  </RoleShell>
                }
              />
              <Route
                path="/warden/routes"
                element={
                  <RoleShell role="Warden">
                    <ModuleShellPage
                      title="Campus Routes"
                      description="Maintain campus locations and calculate the shortest route to a hostel block."
                    />
                  </RoleShell>
                }
              />
              <Route
                path="/warden/analytics"
                element={
                  <RoleShell role="Warden">
                    <ModuleShellPage
                      title="Analytics & Reports"
                      description="Inspect hostel-wide summaries and export formatted CSV reports."
                    />
                  </RoleShell>
                }
              />
              <Route
                path="/warden/profile"
                element={
                  <RoleShell role="Warden">
                    <ProfilePage />
                  </RoleShell>
                }
              />

              <Route path="*" element={<NotFoundPage />} />
            </Routes>
          </BrowserRouter>
        </AuthProvider>
      </ToastProvider>
    </ThemeProvider>
  );
}

export default App;
