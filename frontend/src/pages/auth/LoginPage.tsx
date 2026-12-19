import { useState, type FormEvent } from "react";
import { Link, useNavigate } from "react-router-dom";
import { LogIn, RefreshCw, Terminal } from "lucide-react";
import { ApiError } from "../../api/client";
import { AlertBanner, Button, Card, HostelLogo, Input, ThemeToggle } from "../../components/ui";
import { useAuth } from "../../context/AuthContext";
import { useToast } from "../../context/ToastContext";
import { homeRouteForRole } from "../../routes/ProtectedRoute";

export function LoginPage() {
  const { health, sessionNotice, clearSessionNotice, signIn, refreshHealthAndSession } = useAuth();
  const { showToast } = useToast();
  const navigate = useNavigate();

  const [identifier, setIdentifier] = useState("");
  const [password, setPassword] = useState("");
  const [errorMsg, setErrorMsg] = useState<string | null>(null);
  const [errorHint, setErrorHint] = useState<string | null>(null);
  const [submitting, setSubmitting] = useState(false);
  const [checkingHealth, setCheckingHealth] = useState(false);

  const needsCliSetup = health?.requiresCliSetup === true;

  const handleSubmit = async (e: FormEvent) => {
    e.preventDefault();
    setErrorMsg(null);
    setErrorHint(null);
    clearSessionNotice();

    if (!identifier.trim()) {
      setErrorMsg("Please enter your User ID, Student ID, or Roll Number.");
      return;
    }
    if (password.length === 0) {
      setErrorMsg("Please enter your password.");
      return;
    }

    setSubmitting(true);
    try {
      const signedInUser = await signIn(identifier, password);
      showToast(`Signed in as ${signedInUser.name}.`, "success");
      navigate(homeRouteForRole(signedInUser.role), { replace: true });
    } catch (err) {
      if (err instanceof ApiError) {
        setErrorMsg(err.message);
        const lower = err.message.toLowerCase();
        if (err.status === 403 && lower.includes("pending")) {
          setErrorHint("A Warden needs to approve your registration before you can sign in.");
        } else if (err.status === 403 && lower.includes("rejected")) {
          setErrorHint("Please check with the hostel office for assistance.");
        } else if (err.status === 403 && lower.includes("deactivated")) {
          setErrorHint("Contact the hostel Warden if this account should be active.");
        } else if (err.status === 429) {
          setErrorHint("Please wait a few minutes before trying again.");
        }
      } else {
        setErrorMsg("Something went wrong while signing in. Please try again.");
      }
    } finally {
      setSubmitting(false);
    }
  };

  const handleRefreshHealth = async () => {
    setCheckingHealth(true);
    try {
      await refreshHealthAndSession();
    } finally {
      setCheckingHealth(false);
    }
  };

  return (
    <div className="min-h-screen bg-[var(--bg-app)] px-4 py-6 flex flex-col">
      <header className="mx-auto flex w-full max-w-4xl items-center justify-between">
        <div className="flex items-center gap-2.5">
          <HostelLogo size={32} />
          <div>
            <span className="text-base font-semibold text-[var(--text-heading)]">HostelOS</span>
            <p className="text-xs text-[var(--text-secondary)]">Hostel Management Portal</p>
          </div>
        </div>
        <ThemeToggle />
      </header>

      <main className="mx-auto my-auto w-full max-w-md py-10 space-y-4">
        {needsCliSetup && (
          <AlertBanner
            variant="warning"
            title="Hostel setup required"
            message="Create the first Warden account on the server machine before residents can register or sign in."
            action={
              <Button
                size="sm"
                variant="secondary"
                loading={checkingHealth}
                onClick={() => void handleRefreshHealth()}
              >
                <RefreshCw className="h-3.5 w-3.5" />
                Check again
              </Button>
            }
          />
        )}

        {needsCliSetup && (
          <Card className="text-xs text-[var(--text-secondary)] space-y-1.5">
            <div className="flex items-center gap-2 font-medium text-[var(--text-primary)]">
              <Terminal className="h-4 w-4 text-[var(--brand-primary)]" />
              <span>Run first-time setup command</span>
            </div>
            <code className="block rounded bg-[var(--bg-surface-muted)] px-3 py-2 font-mono text-[var(--text-primary)]">
              .\backend\hostelos_api.exe --setup-warden
            </code>
          </Card>
        )}

        {sessionNotice && !errorMsg && (
          <AlertBanner variant="info" message={sessionNotice} />
        )}

        <Card className="p-6">
          <div className="mb-6">
            <h1 className="text-xl font-semibold text-[var(--text-heading)]">
              Sign in to your account
            </h1>
            <p className="mt-1 text-sm text-[var(--text-secondary)]">
              For hostel residents and wardens.
            </p>
          </div>

          {errorMsg && (
            <AlertBanner
              variant="danger"
              title="Could not sign in"
              message={errorHint ? `${errorMsg} ${errorHint}` : errorMsg}
              className="mb-4"
            />
          )}

          <form onSubmit={(e) => void handleSubmit(e)} className="space-y-4" noValidate>
            <Input
              label="User ID, Student ID, or Roll Number"
              name="identifier"
              placeholder="e.g. 2025STU01 or WRD-101"
              autoComplete="username"
              value={identifier}
              onChange={(e) => setIdentifier(e.target.value)}
              disabled={submitting}
              required
            />

            <Input
              label="Password"
              name="password"
              type="password"
              allowPasswordToggle
              placeholder="Enter your password"
              autoComplete="current-password"
              value={password}
              onChange={(e) => setPassword(e.target.value)}
              disabled={submitting}
              required
            />

            <Button
              type="submit"
              loading={submitting}
              disabled={needsCliSetup}
              className="w-full"
            >
              <LogIn className="h-4 w-4" aria-hidden="true" />
              Sign in
            </Button>
          </form>

          <p className="mt-6 border-t border-[var(--border-subtle)] pt-4 text-center text-sm text-[var(--text-secondary)]">
            New to the hostel?{" "}
            <Link
              to="/register"
              className="font-medium text-[var(--brand-primary)] hover:underline"
            >
              Create a student account
            </Link>
          </p>
        </Card>
      </main>
    </div>
  );
}
