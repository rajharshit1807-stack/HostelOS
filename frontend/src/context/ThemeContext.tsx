import { createContext, useContext, useEffect, useState, type ReactNode } from "react";

export type ThemeMode = "light" | "dark";
export type PortalVariant = "public" | "student" | "warden";

interface ThemeContextValue {
  theme: ThemeMode;
  portalVariant: PortalVariant;
  setPortalVariant: (variant: PortalVariant) => void;
  toggleTheme: () => void;
  setTheme: (mode: ThemeMode) => void;
}

const ThemeContext = createContext<ThemeContextValue | null>(null);

function storageKeyForPortal(variant: PortalVariant): string {
  return `hostelos_theme_${variant}`;
}

function initialPortalVariant(): PortalVariant {
  if (typeof window === "undefined") {
    return "public";
  }
  const path = window.location.pathname;
  if (path.startsWith("/warden")) return "warden";
  if (path.startsWith("/student")) return "student";
  return "public";
}

function readStoredTheme(variant: PortalVariant): ThemeMode {
  try {
    const saved = window.localStorage.getItem(storageKeyForPortal(variant));
    if (saved === "light" || saved === "dark") {
      return saved;
    }
  } catch {
    // Ignore localStorage access restrictions
  }
  // Light mode is always the first-time default for all portals regardless of OS theme
  return "light";
}

export function ThemeProvider({ children }: { children: ReactNode }) {
  const [portalVariant, setPortalVariant] = useState<PortalVariant>(() => initialPortalVariant());
  const [theme, setThemeState] = useState<ThemeMode>(() => readStoredTheme(initialPortalVariant()));

  useEffect(() => {
    setThemeState(readStoredTheme(portalVariant));
  }, [portalVariant]);

  useEffect(() => {
    const root = document.documentElement;
    root.dataset.portal = portalVariant;
    root.classList.toggle("dark", theme === "dark");
  }, [portalVariant, theme]);

  const setTheme = (mode: ThemeMode) => {
    setThemeState(mode);
    try {
      window.localStorage.setItem(storageKeyForPortal(portalVariant), mode);
    } catch {
      // Ignore storage errors
    }
  };

  const toggleTheme = () => {
    setTheme(theme === "dark" ? "light" : "dark");
  };

  return (
    <ThemeContext.Provider
      value={{ theme, portalVariant, setPortalVariant, toggleTheme, setTheme }}
    >
      {children}
    </ThemeContext.Provider>
  );
}

export function useTheme(): ThemeContextValue {
  const ctx = useContext(ThemeContext);
  if (!ctx) {
    throw new Error("useTheme must be used within ThemeProvider.");
  }
  return ctx;
}
