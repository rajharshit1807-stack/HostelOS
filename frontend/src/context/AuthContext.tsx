import {
  createContext,
  useCallback,
  useContext,
  useEffect,
  useState,
  type ReactNode,
} from "react";
import {
  fetchCurrentUser,
  loginRequest,
  logoutRequest,
} from "../api/auth";
import { ApiError, setMemoryCsrfToken, setUnauthorizedHandler } from "../api/client";
import { fetchApiHealth } from "../api/health";
import type { HealthResponse, PublicUserView, StudentProfile } from "../types/api";
import { useTheme } from "./ThemeContext";

export type AuthStatus = "loading" | "authenticated" | "unauthenticated" | "unavailable";

interface AuthContextValue {
  status: AuthStatus;
  user: PublicUserView | null;
  student: StudentProfile | null;
  health: HealthResponse | null;
  sessionNotice: string | null;
  clearSessionNotice: () => void;
  refreshHealthAndSession: () => Promise<void>;
  signIn: (identifier: string, password: string) => Promise<PublicUserView>;
  signOut: () => Promise<void>;
  refreshProfile: () => Promise<void>;
}

const AuthContext = createContext<AuthContextValue | null>(null);

export function AuthProvider({ children }: { children: ReactNode }) {
  const { setPortalVariant } = useTheme();
  const [status, setStatus] = useState<AuthStatus>("loading");
  const [user, setUser] = useState<PublicUserView | null>(null);
  const [student, setStudent] = useState<StudentProfile | null>(null);
  const [health, setHealth] = useState<HealthResponse | null>(null);
  const [sessionNotice, setSessionNotice] = useState<string | null>(null);

  const syncPortalTheme = useCallback(
    (u: PublicUserView | null) => {
      if (!u) {
        setPortalVariant("public");
      } else if (u.role === "Warden") {
        setPortalVariant("warden");
      } else {
        setPortalVariant("student");
      }
    },
    [setPortalVariant]
  );

  const handleSessionExpired = useCallback(() => {
    setMemoryCsrfToken("");
    setUser(null);
    setStudent(null);
    setStatus("unauthenticated");
    syncPortalTheme(null);
    setSessionNotice("Your session expired or the server restarted. Please sign in again.");
  }, [syncPortalTheme]);

  useEffect(() => {
    setUnauthorizedHandler(handleSessionExpired);
    return () => setUnauthorizedHandler(null);
  }, [handleSessionExpired]);

  const refreshHealthAndSession = useCallback(async () => {
    setStatus("loading");
    try {
      const h = await fetchApiHealth();
      setHealth(h);
    } catch {
      setHealth(null);
      setUser(null);
      setStudent(null);
      syncPortalTheme(null);
      setStatus("unavailable");
      return;
    }

    try {
      const me = await fetchCurrentUser();
      setUser(me.user);
      setStudent(me.hasStudent && me.student ? me.student : null);
      syncPortalTheme(me.user);
      setStatus("authenticated");
    } catch (err) {
      setUser(null);
      setStudent(null);
      syncPortalTheme(null);
      if (err instanceof ApiError && (err.isNetworkError || err.status >= 500)) {
        setStatus("unavailable");
      } else {
        setStatus("unauthenticated");
      }
    }
  }, [syncPortalTheme]);

  useEffect(() => {
    void refreshHealthAndSession();
  }, [refreshHealthAndSession]);

  const signIn = async (identifier: string, password: string): Promise<PublicUserView> => {
    setSessionNotice(null);
    const res = await loginRequest(identifier, password);
    setUser(res.user);
    setStudent(res.student ?? null);
    syncPortalTheme(res.user);
    setStatus("authenticated");
    return res.user;
  };

  const signOut = async () => {
    try {
      await logoutRequest();
    } catch {
      // Clear local auth state even if the server already restarted
    } finally {
      setUser(null);
      setStudent(null);
      syncPortalTheme(null);
      setStatus("unauthenticated");
    }
  };

  const refreshProfile = async () => {
    const me = await fetchCurrentUser();
    setUser(me.user);
    setStudent(me.hasStudent && me.student ? me.student : null);
    syncPortalTheme(me.user);
  };

  return (
    <AuthContext.Provider
      value={{
        status,
        user,
        student,
        health,
        sessionNotice,
        clearSessionNotice: () => setSessionNotice(null),
        refreshHealthAndSession,
        signIn,
        signOut,
        refreshProfile,
      }}
    >
      {children}
    </AuthContext.Provider>
  );
}

export function useAuth(): AuthContextValue {
  const ctx = useContext(AuthContext);
  if (!ctx) {
    throw new Error("useAuth must be used within AuthProvider.");
  }
  return ctx;
}
