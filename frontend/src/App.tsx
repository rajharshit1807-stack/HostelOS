import { lazy, Suspense, type ReactNode } from "react";
import { BrowserRouter, Navigate, Route, Routes } from "react-router-dom";
import { AppShell } from "./components/layout/AppShell";
import { LoadingIndicator } from "./components/ui";
import { AuthProvider, useAuth } from "./context/AuthContext";
import { ThemeProvider } from "./context/ThemeContext";
import { ToastProvider } from "./context/ToastContext";
import { LoginPage } from "./pages/auth/LoginPage";
import { RegisterPage } from "./pages/auth/RegisterPage";
import {
  BackendUnavailablePage,
  NotFoundPage,
  RegistrationPendingPage,
} from "./pages/auth/StatusPages";
import { homeRouteForRole, ProtectedRoute, PublicOnlyRoute } from "./routes/ProtectedRoute";
import type { UserRole } from "./types/api";

// Route-level code splitting so Students do not download Warden operational/analytics bundles
const ProfilePage = lazy(() =>
  import("./pages/auth/ProfilePage").then((m) => ({ default: m.ProfilePage }))
);
const StudentDashboardPage = lazy(() =>
  import("./pages/student/StudentPortalPages").then((m) => ({ default: m.StudentDashboardPage }))
);
const StudentComplaintsPage = lazy(() =>
  import("./pages/student/StudentComplaintsPage").then((m) => ({ default: m.StudentComplaintsPage }))
);
const StudentRoomPage = lazy(() =>
  import("./pages/student/StudentRoomPage").then((m) => ({ default: m.StudentRoomPage }))
);
const StudentMessPage = lazy(() =>
  import("./pages/student/StudentMessPage").then((m) => ({ default: m.StudentMessPage }))
);
const StudentLeavesPage = lazy(() =>
  import("./pages/student/StudentLeavesPage").then((m) => ({ default: m.StudentLeavesPage }))
);
const StudentNavigationPage = lazy(() =>
  import("./pages/student/StudentNavigationPage").then((m) => ({ default: m.StudentNavigationPage }))
);
const WardenOverviewPage = lazy(() =>
  import("./pages/warden/WardenPortalPages").then((m) => ({ default: m.WardenOverviewPage }))
);
const WardenUsersPage = lazy(() =>
  import("./pages/warden/WardenUsersPage").then((m) => ({ default: m.WardenUsersPage }))
);
const WardenComplaintsPage = lazy(() =>
  import("./pages/warden/WardenComplaintsPage").then((m) => ({ default: m.WardenComplaintsPage }))
);
const WardenRoomsPage = lazy(() =>
  import("./pages/warden/WardenRoomsPage").then((m) => ({ default: m.WardenRoomsPage }))
);
const WardenMessPage = lazy(() =>
  import("./pages/warden/WardenMessPage").then((m) => ({ default: m.WardenMessPage }))
);
const WardenLeavesPage = lazy(() =>
  import("./pages/warden/WardenLeavesPage").then((m) => ({ default: m.WardenLeavesPage }))
);
const WardenRoutesPage = lazy(() =>
  import("./pages/warden/WardenRoutesPage").then((m) => ({ default: m.WardenRoutesPage }))
);
const WardenAnalyticsPage = lazy(() =>
  import("./pages/warden/WardenAnalyticsPage").then((m) => ({ default: m.WardenAnalyticsPage }))
);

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
      <AppShell>
        <Suspense fallback={<LoadingIndicator label="Loading page..." />}>
          {children}
        </Suspense>
      </AppShell>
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
