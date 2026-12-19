import { useState, type FormEvent } from "react";
import { Link, useNavigate } from "react-router-dom";
import { UserPlus } from "lucide-react";
import { registerStudentRequest } from "../../api/auth";
import { ApiError } from "../../api/client";
import { AlertBanner, Button, Card, HostelLogo, Input, ThemeToggle } from "../../components/ui";
import { useAuth } from "../../context/AuthContext";
import { useToast } from "../../context/ToastContext";

export function RegisterPage() {
  const { health } = useAuth();
  const { showToast } = useToast();
  const navigate = useNavigate();

  const [name, setName] = useState("");
  const [rollNumber, setRollNumber] = useState("");
  const [preferredRoomId, setPreferredRoomId] = useState("");
  const [password, setPassword] = useState("");
  const [confirmPassword, setConfirmPassword] = useState("");
  const [errorMsg, setErrorMsg] = useState<string | null>(null);
  const [submitting, setSubmitting] = useState(false);

  const needsCliSetup = health?.requiresCliSetup === true;

  const handleSubmit = async (e: FormEvent) => {
    e.preventDefault();
    setErrorMsg(null);

    if (!name.trim() || !rollNumber.trim()) {
      setErrorMsg("Please enter both your full name and roll number.");
      return;
    }
    if (password.length < 8 || password.trim().length === 0) {
      setErrorMsg("Choose a password with at least 8 characters (not spaces alone).");
      return;
    }
    if (password !== confirmPassword) {
      setErrorMsg("Passwords do not match.");
      return;
    }

    setSubmitting(true);
    try {
      const res = await registerStudentRequest({
        name,
        rollNumber,
        password,
        preferredRoomId,
      });
      showToast("Registration submitted for Warden review.", "success");
      navigate("/register/pending", {
        replace: true,
        state: {
          studentId: res.studentId,
          userId: res.userId,
          name: name.trim(),
          rollNumber: rollNumber.trim(),
        },
      });
    } catch (err) {
      setErrorMsg(err instanceof ApiError ? err.message : "Could not complete registration.");
    } finally {
      setSubmitting(false);
    }
  };

  return (
    <div className="min-h-screen bg-[var(--bg-app)] px-4 py-6 flex flex-col">
      <header className="mx-auto flex w-full max-w-4xl items-center justify-between">
        <Link to="/login" className="flex items-center gap-2.5">
          <HostelLogo size={32} />
          <div>
            <span className="text-base font-semibold text-[var(--text-heading)]">HostelOS</span>
            <p className="text-xs text-[var(--text-secondary)]">Student Registration</p>
          </div>
        </Link>
        <ThemeToggle />
      </header>

      <main className="mx-auto my-auto w-full max-w-md py-8 space-y-4">
        {needsCliSetup && (
          <AlertBanner
            variant="warning"
            title="Hostel setup incomplete"
            message="Student registration is disabled until a Warden completes initial local setup."
          />
        )}

        <Card className="p-6">
          <div className="mb-6">
            <h1 className="text-xl font-semibold text-[var(--text-heading)]">
              Create your student account
            </h1>
            <p className="mt-1 text-sm text-[var(--text-secondary)]">
              Once submitted, your Warden will review and activate your account.
            </p>
          </div>

          {errorMsg && (
            <AlertBanner variant="danger" message={errorMsg} className="mb-4" />
          )}

          <form onSubmit={(e) => void handleSubmit(e)} className="space-y-4" noValidate>
            <Input
              label="Full Name"
              name="name"
              placeholder="e.g. Aarav Mehta"
              value={name}
              onChange={(e) => setName(e.target.value)}
              disabled={submitting}
              required
            />

            <Input
              label="Roll Number"
              name="rollNumber"
              placeholder="e.g. 2025CS101"
              value={rollNumber}
              onChange={(e) => setRollNumber(e.target.value)}
              disabled={submitting}
              required
            />

            <Input
              label="Preferred Room ID (Optional)"
              name="preferredRoomId"
              placeholder="Leave blank if you do not have one"
              hint="If your hostel assigned a room code beforehand, enter it here."
              value={preferredRoomId}
              onChange={(e) => setPreferredRoomId(e.target.value)}
              disabled={submitting}
            />

            <Input
              label="Password"
              name="password"
              type="password"
              allowPasswordToggle
              autoComplete="new-password"
              placeholder="At least 8 characters"
              value={password}
              onChange={(e) => setPassword(e.target.value)}
              disabled={submitting}
              required
            />

            <Input
              label="Confirm Password"
              name="confirmPassword"
              type="password"
              allowPasswordToggle
              autoComplete="new-password"
              placeholder="Re-enter your password"
              value={confirmPassword}
              onChange={(e) => setConfirmPassword(e.target.value)}
              disabled={submitting}
              required
            />

            <Button
              type="submit"
              loading={submitting}
              disabled={needsCliSetup}
              className="w-full"
            >
              <UserPlus className="h-4 w-4" aria-hidden="true" />
              Register account
            </Button>
          </form>

          <p className="mt-6 border-t border-[var(--border-subtle)] pt-4 text-center text-sm text-[var(--text-secondary)]">
            Already have an account?{" "}
            <Link to="/login" className="font-medium text-[var(--brand-primary)] hover:underline">
              Back to Sign in
            </Link>
          </p>
        </Card>
      </main>
    </div>
  );
}
