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
import { StudentDashboardPage } from "./pages/student/StudentPortalPages";
import { StudentComplaintsPage } from "./pages/student/StudentComplaintsPage";
import { StudentLeavesPage } from "./pages/student/StudentLeavesPage";
import { StudentMessPage } from "./pages/student/StudentMessPage";
import { StudentNavigationPage } from "./pages/student/StudentNavigationPage";
import { StudentRoomPage } from "./pages/student/StudentRoomPage";
import { WardenAnalyticsPage } from "./pages/warden/WardenAnalyticsPage";
import { WardenComplaintsPage } from "./pages/warden/WardenComplaintsPage";
import { WardenLeavesPage } from "./pages/warden/WardenLeavesPage";
import { WardenMessPage } from "./pages/warden/WardenMessPage";
import { WardenOverviewPage } from "./pages/warden/WardenPortalPages";
import { WardenRoomsPage } from "./pages/warden/WardenRoomsPage";
import { WardenRoutesPage } from "./pages/warden/WardenRoutesPage";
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
                    <StudentMessPage />
                  </RoleShell>
                }
              />
              <Route
                path="/student/leaves"
                element={
                  <RoleShell role="Student">
                    <StudentLeavesPage />
                  </RoleShell>
                }
              />
              <Route
                path="/student/navigation"
                element={
                  <RoleShell role="Student">
                    <StudentNavigationPage />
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
                    <WardenMessPage />
                  </RoleShell>
                }
              />
              <Route
                path="/warden/leaves"
                element={
                  <RoleShell role="Warden">
                    <WardenLeavesPage />
                  </RoleShell>
                }
              />
              <Route
                path="/warden/routes"
                element={
                  <RoleShell role="Warden">
                    <WardenRoutesPage />
                  </RoleShell>
                }
              />
              <Route
                path="/warden/analytics"
                element={
                  <RoleShell role="Warden">
                    <WardenAnalyticsPage />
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
