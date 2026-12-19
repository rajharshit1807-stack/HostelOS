import { useEffect, useState, type FormEvent } from "react";
import { KeyRound, RefreshCw, Save } from "lucide-react";
import { changePasswordRequest, updateOwnNameRequest } from "../../api/auth";
import { ApiError } from "../../api/client";
import { AlertBanner, Badge, Button, Card, Input } from "../../components/ui";
import { useAuth } from "../../context/AuthContext";
import { useToast } from "../../context/ToastContext";
import { formatMemberDate } from "../../utils/format";

export function ProfilePage() {
  const { user, student, refreshProfile } = useAuth();
  const { showToast } = useToast();

  const [displayName, setDisplayName] = useState(user?.name ?? "");
  const [nameError, setNameError] = useState<string | null>(null);
  const [savingName, setSavingName] = useState(false);

  const [currentPassword, setCurrentPassword] = useState("");
  const [newPassword, setNewPassword] = useState("");
  const [confirmPassword, setConfirmPassword] = useState("");
  const [passError, setPassError] = useState<string | null>(null);
  const [savingPass, setSavingPass] = useState(false);

  const [refreshing, setRefreshing] = useState(false);

  useEffect(() => {
    if (user?.name) {
      setDisplayName(user.name);
    }
  }, [user?.name]);

  if (!user) {
    return null;
  }

  const handleRefresh = async () => {
    setRefreshing(true);
    try {
      await refreshProfile();
      showToast("Account details updated.", "info");
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not refresh account details.", "error");
    } finally {
      setRefreshing(false);
    }
  };

  const handleUpdateName = async (e: FormEvent) => {
    e.preventDefault();
    setNameError(null);

    if (!displayName.trim()) {
      setNameError("Display name cannot be blank.");
      return;
    }

    setSavingName(true);
    try {
      await updateOwnNameRequest(displayName);
      await refreshProfile();
      showToast("Your display name has been updated.", "success");
    } catch (err) {
      setNameError(err instanceof ApiError ? err.message : "Could not update display name.");
    } finally {
      setSavingName(false);
    }
  };

  const handleChangePassword = async (e: FormEvent) => {
    e.preventDefault();
    setPassError(null);

    if (currentPassword.length === 0) {
      setPassError("Please enter your current password.");
      return;
    }
    if (newPassword.length < 8 || newPassword.trim().length === 0) {
      setPassError("New password must be at least 8 characters and not spaces alone.");
      return;
    }
    if (newPassword !== confirmPassword) {
      setPassError("New password and confirmation do not match.");
      return;
    }

    setSavingPass(true);
    try {
      await changePasswordRequest(currentPassword, newPassword);
      setCurrentPassword("");
      setNewPassword("");
      setConfirmPassword("");
      showToast("Password changed successfully.", "success");
    } catch (err) {
      setPassError(err instanceof ApiError ? err.message : "Could not change password.");
    } finally {
      setSavingPass(false);
    }
  };

  return (
    <div className="max-w-4xl space-y-6">
      <Card>
        <div className="mb-4 flex flex-wrap items-start justify-between gap-3 border-b border-[var(--border-subtle)] pb-4">
          <div>
            <h2 className="text-base font-semibold text-[var(--text-heading)]">
              Account Details
            </h2>
            <p className="mt-0.5 text-sm text-[var(--text-secondary)]">
              View your account details.
            </p>
          </div>
          <Button
            size="sm"
            variant="secondary"
            loading={refreshing}
            onClick={() => void handleRefresh()}
          >
            <RefreshCw className="h-3.5 w-3.5" />
            Refresh
          </Button>
        </div>

        <dl className="divide-y divide-[var(--border-subtle)] text-sm">
          <div className="grid grid-cols-1 gap-1 py-3 sm:grid-cols-3 sm:gap-4">
            <dt className="text-[var(--text-secondary)]">Name</dt>
            <dd className="font-medium text-[var(--text-heading)] sm:col-span-2">{user.name}</dd>
          </div>

          <div className="grid grid-cols-1 gap-1 py-3 sm:grid-cols-3 sm:gap-4">
            <dt className="text-[var(--text-secondary)]">Role & Status</dt>
            <dd className="flex flex-wrap items-center gap-2 sm:col-span-2">
              <Badge variant={user.role === "Warden" ? "info" : "neutral"}>{user.role}</Badge>
              <Badge variant={user.active ? "success" : "danger"}>
                {user.active ? "Active" : "Inactive"}
              </Badge>
              {user.approvalStatus !== "Approved" && (
                <Badge variant="warning">{user.approvalStatus}</Badge>
              )}
            </dd>
          </div>

          {student ? (
            <>
              <div className="grid grid-cols-1 gap-1 py-3 sm:grid-cols-3 sm:gap-4">
                <dt className="text-[var(--text-secondary)]">Roll Number</dt>
                <dd className="font-mono text-[var(--text-primary)] sm:col-span-2">
                  {student.rollNumber}
                </dd>
              </div>
              <div className="grid grid-cols-1 gap-1 py-3 sm:grid-cols-3 sm:gap-4">
                <dt className="text-[var(--text-secondary)]">Student ID</dt>
                <dd className="font-mono text-[var(--text-primary)] sm:col-span-2">
                  {student.studentId}
                </dd>
              </div>
              {student.preferredRoomId && (
                <div className="grid grid-cols-1 gap-1 py-3 sm:grid-cols-3 sm:gap-4">
                  <dt className="text-[var(--text-secondary)]">Preferred Room</dt>
                  <dd className="font-mono text-[var(--text-primary)] sm:col-span-2">
                    {student.preferredRoomId}
                  </dd>
                </div>
              )}
            </>
          ) : (
            <div className="grid grid-cols-1 gap-1 py-3 sm:grid-cols-3 sm:gap-4">
              <dt className="text-[var(--text-secondary)]">User ID</dt>
              <dd className="font-mono text-[var(--text-primary)] sm:col-span-2">
                {user.userId}
              </dd>
            </div>
          )}

          <div className="grid grid-cols-1 gap-1 py-3 sm:grid-cols-3 sm:gap-4">
            <dt className="text-[var(--text-secondary)]">Member since</dt>
            <dd className="text-[var(--text-primary)] sm:col-span-2">
              {formatMemberDate(user.createdAt)}
            </dd>
          </div>
        </dl>
      </Card>

      <div className="grid grid-cols-1 gap-6 md:grid-cols-2">
        <Card>
          <div className="mb-4">
            <h2 className="text-base font-semibold text-[var(--text-heading)]">Display Name</h2>
            <p className="mt-0.5 text-sm text-[var(--text-secondary)]">
              Change how your name appears in HostelOS.
            </p>
          </div>
          {nameError && (
            <AlertBanner variant="danger" message={nameError} className="mb-4" />
          )}
          <form onSubmit={(e) => void handleUpdateName(e)} className="space-y-4" noValidate>
            <Input
              label="Full Name"
              name="displayName"
              value={displayName}
              onChange={(e) => setDisplayName(e.target.value)}
              disabled={savingName}
              required
            />
            <Button type="submit" loading={savingName}>
              <Save className="h-4 w-4" aria-hidden="true" />
              Save Name
            </Button>
          </form>
        </Card>

        <Card>
          <div className="mb-4">
            <h2 className="text-base font-semibold text-[var(--text-heading)]">
              Change Password
            </h2>
            <p className="mt-0.5 text-sm text-[var(--text-secondary)]">
              Update the password used to sign in to your account.
            </p>
          </div>
          {passError && (
            <AlertBanner variant="danger" message={passError} className="mb-4" />
          )}
          <form onSubmit={(e) => void handleChangePassword(e)} className="space-y-4" noValidate>
            <Input
              label="Current Password"
              name="currentPassword"
              type="password"
              allowPasswordToggle
              autoComplete="current-password"
              value={currentPassword}
              onChange={(e) => setCurrentPassword(e.target.value)}
              disabled={savingPass}
              required
            />
            <Input
              label="New Password"
              name="newPassword"
              type="password"
              allowPasswordToggle
              autoComplete="new-password"
              hint="Minimum 8 characters. Exact spacing is preserved."
              value={newPassword}
              onChange={(e) => setNewPassword(e.target.value)}
              disabled={savingPass}
              required
            />
            <Input
              label="Confirm New Password"
              name="confirmNewPassword"
              type="password"
              allowPasswordToggle
              autoComplete="new-password"
              value={confirmPassword}
              onChange={(e) => setConfirmPassword(e.target.value)}
              disabled={savingPass}
              required
            />
            <Button type="submit" loading={savingPass}>
              <KeyRound className="h-4 w-4" aria-hidden="true" />
              Update Password
            </Button>
          </form>
        </Card>
      </div>
    </div>
  );
}
