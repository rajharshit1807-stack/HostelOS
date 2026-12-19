import type { ReactNode } from "react";
import { Navigate, useLocation } from "react-router-dom";
import { LoadingIndicator } from "../components/ui";
import { useAuth } from "../context/AuthContext";
import { BackendUnavailablePage, UnauthorizedPage } from "../pages/auth/StatusPages";
import type { UserRole } from "../types/api";

export function homeRouteForRole(role: UserRole): string {
  return role === "Warden" ? "/warden/overview" : "/student/dashboard";
}

export function ProtectedRoute({
  allowedRoles,
  children,
}: {
  allowedRoles: UserRole[];
  children: ReactNode;
}) {
  const { status, user } = useAuth();
  const location = useLocation();

  if (status === "loading") {
    return <LoadingIndicator fullScreen label="Verifying HostelOS session..." />;
  }
  if (status === "unavailable") {
    return <BackendUnavailablePage />;
  }
  if (status === "unauthenticated" || !user) {
    return <Navigate to="/login" state={{ from: location.pathname }} replace />;
  }
  if (!allowedRoles.includes(user.role)) {
    return <UnauthorizedPage />;
  }
  return <>{children}</>;
}

export function PublicOnlyRoute({ children }: { children: ReactNode }) {
  const { status, user } = useAuth();

  if (status === "loading") {
    return <LoadingIndicator fullScreen label="Connecting to HostelOS..." />;
  }
  if (status === "unavailable") {
    return <BackendUnavailablePage />;
  }
  if (status === "authenticated" && user) {
    return <Navigate to={homeRouteForRole(user.role)} replace />;
  }
  return <>{children}</>;
}
