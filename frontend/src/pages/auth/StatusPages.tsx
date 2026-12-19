import { useState } from "react";
import { Link, useLocation } from "react-router-dom";
import { Clock, FileQuestion, RefreshCw, ServerOff, ShieldAlert } from "lucide-react";
import { Badge, Button, Card, HostelLogo, ThemeToggle } from "../../components/ui";
import { useAuth } from "../../context/AuthContext";
import { homeRouteForRole } from "../../routes/ProtectedRoute";

interface PendingLocationState {
  studentId?: string;
  userId?: string;
  name?: string;
  rollNumber?: string;
}

export function RegistrationPendingPage() {
  const location = useLocation();
  const state = (location.state as PendingLocationState | null) ?? null;

  return (
    <div className="min-h-screen bg-[var(--bg-app)] px-4 py-10 flex items-center justify-center">
      <Card className="w-full max-w-md space-y-5 p-6">
        <div className="flex items-center justify-between gap-3">
          <HostelLogo size={32} />
          <Badge variant="warning">Pending Approval</Badge>
        </div>

        <div className="space-y-1.5">
          <div className="flex items-center gap-2 text-[var(--status-warning)]">
            <Clock className="h-4 w-4" aria-hidden="true" />
            <span className="text-xs font-medium uppercase tracking-wide">Request received</span>
          </div>
          <h1 className="text-xl font-semibold text-[var(--text-heading)]">
            Thanks for registering
          </h1>
          <p className="text-sm text-[var(--text-secondary)]">
            Your details have been sent to the hostel Warden. You can sign in as soon as your account is approved.
          </p>
        </div>

        {state?.studentId && (
          <dl className="divide-y divide-[var(--border-subtle)] rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface-muted)] px-4 text-sm">
            {state.name && (
              <div className="flex justify-between py-2.5 gap-4">
                <dt className="text-[var(--text-secondary)]">Name</dt>
                <dd className="font-medium text-[var(--text-primary)]">{state.name}</dd>
              </div>
            )}
            <div className="flex justify-between py-2.5 gap-4">
              <dt className="text-[var(--text-secondary)]">Student ID</dt>
              <dd className="font-mono font-medium text-[var(--text-primary)]">{state.studentId}</dd>
            </div>
            {state.rollNumber && (
              <div className="flex justify-between py-2.5 gap-4">
                <dt className="text-[var(--text-secondary)]">Roll Number</dt>
                <dd className="font-mono font-medium text-[var(--text-primary)]">{state.rollNumber}</dd>
              </div>
            )}
          </dl>
        )}

        <Link to="/login" className="block">
          <Button className="w-full">Back to Sign in</Button>
        </Link>
      </Card>
    </div>
  );
}

export function BackendUnavailablePage() {
  const { refreshHealthAndSession } = useAuth();
  const [retrying, setRetrying] = useState(false);

  const handleRetry = async () => {
    setRetrying(true);
    try {
      await refreshHealthAndSession();
    } finally {
      setRetrying(false);
    }
  };

  return (
    <div className="min-h-screen bg-[var(--bg-app)] px-4 py-10 flex flex-col items-center justify-center">
      <div className="mb-4 flex w-full max-w-md items-center justify-between">
        <div className="flex items-center gap-2">
          <HostelLogo size={28} />
          <span className="text-sm font-semibold text-[var(--text-heading)]">HostelOS</span>
        </div>
        <ThemeToggle />
      </div>
      <Card className="w-full max-w-md space-y-4 p-6">
        <div className="flex h-10 w-10 items-center justify-center rounded-lg bg-[var(--status-danger-bg)] text-[var(--status-danger)]">
          <ServerOff className="h-5 w-5" aria-hidden="true" />
        </div>
        <div>
          <h1 className="text-lg font-semibold text-[var(--text-heading)]">
            Unable to reach HostelOS server
          </h1>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            The hostel management service is not responding right now. Start the server locally and try again.
          </p>
        </div>
        <Button onClick={() => void handleRetry()} loading={retrying} className="w-full">
          <RefreshCw className="h-4 w-4" aria-hidden="true" />
          Try again
        </Button>
      </Card>
    </div>
  );
}

export function UnauthorizedPage() {
  const { user } = useAuth();
  const homePath = user ? homeRouteForRole(user.role) : "/login";

  return (
    <div className="min-h-screen bg-[var(--bg-app)] px-4 py-10 flex items-center justify-center">
      <Card className="w-full max-w-md space-y-4 p-6">
        <div className="flex h-10 w-10 items-center justify-center rounded-lg bg-[var(--status-danger-bg)] text-[var(--status-danger)]">
          <ShieldAlert className="h-5 w-5" aria-hidden="true" />
        </div>
        <div>
          <h1 className="text-lg font-semibold text-[var(--text-heading)]">
            Access restricted
          </h1>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Your account ({user?.role ?? "Guest"}) does not have permission to open this page.
          </p>
        </div>
        <Link to={homePath}>
          <Button className="w-full">Go to my portal</Button>
        </Link>
      </Card>
    </div>
  );
}

export function NotFoundPage() {
  const { user } = useAuth();
  const homePath = user ? homeRouteForRole(user.role) : "/login";

  return (
    <div className="min-h-screen bg-[var(--bg-app)] px-4 py-10 flex items-center justify-center">
      <Card className="w-full max-w-md space-y-4 p-6">
        <div className="flex h-10 w-10 items-center justify-center rounded-lg bg-[var(--bg-surface-muted)] text-[var(--text-secondary)]">
          <FileQuestion className="h-5 w-5" aria-hidden="true" />
        </div>
        <div>
          <h1 className="text-lg font-semibold text-[var(--text-heading)]">
            Page not found
          </h1>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            The page you tried to open does not exist.
          </p>
        </div>
        <Link to={homePath}>
          <Button className="w-full">Return to HostelOS</Button>
        </Link>
      </Card>
    </div>
  );
}
