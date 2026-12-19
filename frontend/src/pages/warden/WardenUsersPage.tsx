import { useCallback, useEffect, useMemo, useState, type FormEvent } from "react";
import { UserPlus } from "lucide-react";
import { ApiError } from "../../api/client";
import { listPublicRooms, listWardenRooms } from "../../api/rooms";
import {
  createWardenAccount,
  listStudents,
  listUsers,
  reviewStudentApproval,
  setUserActiveStatus,
} from "../../api/users";
import {
  AlertBanner,
  Badge,
  Button,
  ConfirmationDialog,
  DataTable,
  Input,
  Modal,
  Select,
  type TableColumn,
} from "../../components/ui";
import { useAuth } from "../../context/AuthContext";
import { useToast } from "../../context/ToastContext";
import type {
  PublicUserView,
  RoomAvailabilityDto,
  RoomWardenDto,
  StudentProfile,
} from "../../types/api";
import { formatDateTimeIST, formatMemberDate } from "../../utils/format";

type TabKey = "pending" | "students" | "accounts";

interface JoinedStudentRow {
  student: StudentProfile;
  user: PublicUserView | null;
  allocatedRoomLabel: string;
}

function approvalBadgeVariant(status: string): "warning" | "success" | "danger" | "neutral" {
  if (status === "Pending") return "warning";
  if (status === "Approved") return "success";
  if (status === "Rejected") return "danger";
  return "neutral";
}

export function WardenUsersPage() {
  const { user: currentUser } = useAuth();
  const { showToast } = useToast();

  const [activeTab, setActiveTab] = useState<TabKey>("pending");
  const [students, setStudents] = useState<StudentProfile[]>([]);
  const [users, setUsers] = useState<PublicUserView[]>([]);
  const [allPublicRooms, setAllPublicRooms] = useState<RoomAvailabilityDto[]>([]);
  const [wardenRooms, setWardenRooms] = useState<RoomWardenDto[]>([]);
  const [loading, setLoading] = useState(true);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);

  // Filters
  const [studentQuery, setStudentQuery] = useState("");
  const [approvalFilter, setApprovalFilter] = useState("all");
  const [accountRoleFilter, setAccountRoleFilter] = useState("all");
  const [accountQuery, setAccountQuery] = useState("");

  // Approval modal state
  const [approveTarget, setApproveTarget] = useState<JoinedStudentRow | null>(null);
  const [selectedRoomId, setSelectedRoomId] = useState("");
  const [submittingApproval, setSubmittingApproval] = useState(false);

  // Reject confirmation state
  const [rejectTarget, setRejectTarget] = useState<JoinedStudentRow | null>(null);
  const [submittingReject, setSubmittingReject] = useState(false);

  // Detail modal state
  const [detailTarget, setDetailTarget] = useState<JoinedStudentRow | null>(null);

  // Account activation toggle confirmation state
  const [activeToggleTarget, setActiveToggleTarget] = useState<{
    user: PublicUserView;
    nextActive: boolean;
  } | null>(null);
  const [togglingActive, setTogglingActive] = useState(false);

  // Create Warden modal state
  const [createWardenOpen, setCreateWardenOpen] = useState(false);
  const [wardenName, setWardenName] = useState("");
  const [wardenPassword, setWardenPassword] = useState("");
  const [creatingWarden, setCreatingWarden] = useState(false);
  const [createWardenError, setCreateWardenError] = useState<string | null>(null);

  const loadData = useCallback(async () => {
    setLoading(true);
    setErrorMsg(null);
    try {
      const [allStudents, allUsers, pubRooms, allWardenRooms] = await Promise.all([
        listStudents("all"),
        listUsers(),
        listPublicRooms({ onlyAvailable: false }),
        listWardenRooms(),
      ]);
      setStudents(allStudents);
      setUsers(allUsers);
      setAllPublicRooms(pubRooms);
      setWardenRooms(allWardenRooms);
    } catch (err) {
      const msg = err instanceof ApiError ? err.message : "Failed to load student and user records.";
      setErrorMsg(msg);
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    void loadData();
  }, [loadData]);

  const userMap = useMemo(() => {
    const map = new Map<string, PublicUserView>();
    for (const u of users) {
      map.set(u.userId, u);
    }
    return map;
  }, [users]);

  const availableRooms = useMemo(
    () => allPublicRooms.filter((r) => r.active && r.availableBeds > 0),
    [allPublicRooms]
  );

  const studentRoomMap = useMemo(() => {
    const map = new Map<string, string>();
    const publicByRoomId = new Map<string, RoomAvailabilityDto>();
    for (const pr of allPublicRooms) {
      publicByRoomId.set(pr.roomId, pr);
    }
    for (const room of wardenRooms) {
      const pub = publicByRoomId.get(room.roomId);
      const label = pub
        ? `${pub.blockName} — ${room.roomNumber} (${room.roomId})`
        : `${room.roomNumber} (${room.roomId})`;
      for (const occId of room.occupantIds) {
        map.set(occId, label);
      }
    }
    return map;
  }, [wardenRooms, allPublicRooms]);

  const joinedStudents = useMemo<JoinedStudentRow[]>(() => {
    return students.map((student) => ({
      student,
      user: userMap.get(student.userId) ?? null,
      allocatedRoomLabel: studentRoomMap.get(student.studentId) ?? "Not allocated",
    }));
  }, [students, userMap, studentRoomMap]);

  const pendingStudents = useMemo(() => {
    return joinedStudents.filter((row) => row.user?.approvalStatus === "Pending");
  }, [joinedStudents]);

  const filteredStudents = useMemo(() => {
    const q = studentQuery.trim().toLowerCase();
    return joinedStudents.filter((row) => {
      if (approvalFilter !== "all" && row.user?.approvalStatus !== approvalFilter) {
        return false;
      }
      if (!q) return true;
      return (
        row.student.studentId.toLowerCase().includes(q) ||
        row.student.rollNumber.toLowerCase().includes(q) ||
        row.student.userId.toLowerCase().includes(q) ||
        (row.user?.name.toLowerCase().includes(q) ?? false) ||
        row.student.preferredRoomId.toLowerCase().includes(q)
      );
    });
  }, [joinedStudents, studentQuery, approvalFilter]);

  const filteredUsers = useMemo(() => {
    const q = accountQuery.trim().toLowerCase();
    return users.filter((u) => {
      if (accountRoleFilter !== "all" && u.role !== accountRoleFilter) {
        return false;
      }
      if (!q) return true;
      return u.userId.toLowerCase().includes(q) || u.name.toLowerCase().includes(q);
    });
  }, [users, accountRoleFilter, accountQuery]);

  const activeWardenCount = useMemo(
    () => users.filter((u) => u.role === "Warden" && u.active && u.approvalStatus === "Approved").length,
    [users]
  );

  const openApproveModal = (row: JoinedStudentRow) => {
    setApproveTarget(row);
    const pref = row.student.preferredRoomId.trim();
    const matchingOpen = availableRooms.find(
      (r) =>
        r.roomId.toLowerCase() === pref.toLowerCase() ||
        r.roomNumber.toLowerCase() === pref.toLowerCase()
    );
    setSelectedRoomId(matchingOpen ? matchingOpen.roomId : "");
  };

  const handleConfirmApprove = async () => {
    if (!approveTarget) return;
    setSubmittingApproval(true);
    try {
      const res = await reviewStudentApproval(approveTarget.student.studentId, {
        approve: true,
        allocateRoomId: selectedRoomId || undefined,
      });
      showToast(res.message, "success");
      setApproveTarget(null);
      await loadData();
    } catch (err) {
      const msg = err instanceof ApiError ? err.message : "Unable to approve student.";
      showToast(msg, "error");
    } finally {
      setSubmittingApproval(false);
    }
  };

  const handleConfirmReject = async () => {
    if (!rejectTarget) return;
    setSubmittingReject(true);
    try {
      const res = await reviewStudentApproval(rejectTarget.student.studentId, {
        approve: false,
      });
      showToast(res.message, "info");
      setRejectTarget(null);
      await loadData();
    } catch (err) {
      const msg = err instanceof ApiError ? err.message : "Unable to reject registration.";
      showToast(msg, "error");
    } finally {
      setSubmittingReject(false);
    }
  };

  const handleConfirmActiveToggle = async () => {
    if (!activeToggleTarget) return;
    setTogglingActive(true);
    try {
      const res = await setUserActiveStatus(
        activeToggleTarget.user.userId,
        activeToggleTarget.nextActive
      );
      showToast(res.message, "success");
      setActiveToggleTarget(null);
      await loadData();
    } catch (err) {
      const msg = err instanceof ApiError ? err.message : "Unable to update account status.";
      showToast(msg, "error");
    } finally {
      setTogglingActive(false);
    }
  };

  const handleCreateWarden = async (e: FormEvent) => {
    e.preventDefault();
    setCreateWardenError(null);
    if (!wardenName.trim()) {
      setCreateWardenError("Warden full name is required.");
      return;
    }
    if (wardenPassword.length === 0) {
      setCreateWardenError("Password cannot be empty.");
      return;
    }
    setCreatingWarden(true);
    try {
      const res = await createWardenAccount({
        name: wardenName.trim(),
        password: wardenPassword,
      });
      showToast(`Warden account ${res.wardenId} created.`, "success");
      setCreateWardenOpen(false);
      setWardenName("");
      setWardenPassword("");
      await loadData();
    } catch (err) {
      const msg = err instanceof ApiError ? err.message : "Unable to create Warden account.";
      setCreateWardenError(msg);
    } finally {
      setCreatingWarden(false);
    }
  };

  const pendingColumns: TableColumn<JoinedStudentRow>[] = [
    {
      key: "student",
      header: "Student",
      render: (r) => (
        <div>
          <p className="font-medium text-[var(--text-heading)]">{r.user?.name ?? "Unknown"}</p>
          <p className="text-xs text-[var(--text-secondary)]">
            {r.student.studentId} • Roll {r.student.rollNumber}
          </p>
        </div>
      ),
    },
    {
      key: "preferred",
      header: "Preferred Room",
      render: (r) => (
        <span className="text-sm text-[var(--text-primary)]">
          {r.student.preferredRoomId || "No preference"}
        </span>
      ),
    },
    {
      key: "registered",
      header: "Registered On",
      render: (r) => (
        <span className="text-xs text-[var(--text-secondary)]">
          {r.user ? formatMemberDate(r.user.createdAt) : "—"}
        </span>
      ),
    },
    {
      key: "actions",
      header: "Review Actions",
      className: "text-right",
      render: (r) => (
        <div className="flex justify-end gap-2">
          <Button size="sm" onClick={() => openApproveModal(r)}>
            Approve
          </Button>
          <Button size="sm" variant="danger" onClick={() => setRejectTarget(r)}>
            Reject
          </Button>
        </div>
      ),
    },
  ];

  const studentColumns: TableColumn<JoinedStudentRow>[] = [
    {
      key: "name",
      header: "Student",
      render: (r) => (
        <div>
          <p className="font-medium text-[var(--text-heading)]">{r.user?.name ?? "—"}</p>
          <p className="text-xs text-[var(--text-secondary)]">
            {r.student.studentId} • Roll {r.student.rollNumber}
          </p>
        </div>
      ),
    },
    {
      key: "approval",
      header: "Approval",
      render: (r) => (
        <Badge variant={approvalBadgeVariant(r.user?.approvalStatus ?? "")}>
          {r.user?.approvalStatus ?? "Unknown"}
        </Badge>
      ),
    },
    {
      key: "room",
      header: "Room",
      render: (r) => (
        <span className="text-xs text-[var(--text-primary)]">{r.allocatedRoomLabel}</span>
      ),
    },
    {
      key: "active",
      header: "Account",
      render: (r) => (
        <Badge variant={r.user?.active ? "success" : "neutral"}>
          {r.user?.active ? "Active" : "Inactive"}
        </Badge>
      ),
    },
    {
      key: "actions",
      header: "Actions",
      className: "text-right",
      render: (r) => (
        <div className="flex justify-end gap-2">
          <Button size="sm" variant="ghost" onClick={() => setDetailTarget(r)}>
            Details
          </Button>
          {r.user?.approvalStatus === "Pending" && (
            <Button size="sm" onClick={() => openApproveModal(r)}>
              Approve
            </Button>
          )}
          {r.user && (
            <Button
              size="sm"
              variant="secondary"
              onClick={() =>
                setActiveToggleTarget({ user: r.user!, nextActive: !r.user!.active })
              }
            >
              {r.user.active ? "Deactivate" : "Activate"}
            </Button>
          )}
        </div>
      ),
    },
  ];

  const userColumns: TableColumn<PublicUserView>[] = [
    {
      key: "user",
      header: "Account",
      render: (u) => (
        <div>
          <p className="font-medium text-[var(--text-heading)]">{u.name}</p>
          <p className="text-xs text-[var(--text-secondary)]">{u.userId}</p>
        </div>
      ),
    },
    {
      key: "role",
      header: "Role",
      render: (u) => <Badge variant={u.role === "Warden" ? "info" : "neutral"}>{u.role}</Badge>,
    },
    {
      key: "approval",
      header: "Approval",
      render: (u) => (
        <Badge variant={approvalBadgeVariant(u.approvalStatus)}>{u.approvalStatus}</Badge>
      ),
    },
    {
      key: "status",
      header: "Status",
      render: (u) => (
        <Badge variant={u.active ? "success" : "neutral"}>
          {u.active ? "Active" : "Inactive"}
        </Badge>
      ),
    },
    {
      key: "created",
      header: "Created",
      render: (u) => (
        <span className="text-xs text-[var(--text-secondary)]">
          {formatMemberDate(u.createdAt)}
        </span>
      ),
    },
    {
      key: "action",
      header: "Access",
      className: "text-right",
      render: (u) => {
        const isLastActiveWarden =
          u.role === "Warden" && u.active && activeWardenCount <= 1;
        return (
          <Button
            size="sm"
            variant={u.active ? "secondary" : "primary"}
            disabled={isLastActiveWarden}
            title={
              isLastActiveWarden
                ? "Cannot deactivate the last active Warden account"
                : undefined
            }
            onClick={() => setActiveToggleTarget({ user: u, nextActive: !u.active })}
          >
            {u.active ? "Deactivate" : "Activate"}
          </Button>
        );
      },
    },
  ];

  const roomSelectOptions = [
    { value: "", label: "Do not allocate a room yet" },
    ...availableRooms.map((r) => ({
      value: r.roomId,
      label: `${r.blockName} — Room ${r.roomNumber} (${r.roomId}, ${r.availableBeds} bed${
        r.availableBeds === 1 ? "" : "s"
      } free)`,
    })),
  ];

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-[var(--border-subtle)] pb-4">
        <div>
          <h2 className="text-xl font-semibold text-[var(--text-heading)]">Students & Users</h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Review new student registrations, manage resident accounts, and create Warden logins.
          </p>
        </div>
        <div className="flex items-center gap-2">
          <Button variant="secondary" size="sm" onClick={() => void loadData()}>
            Refresh
          </Button>
          <Button size="sm" onClick={() => setCreateWardenOpen(true)}>
            <UserPlus className="h-4 w-4" aria-hidden="true" />
            Add Warden
          </Button>
        </div>
      </div>

      {errorMsg && <AlertBanner variant="danger" title="Error loading accounts" message={errorMsg} />}

      {/* Compact Summary Strip */}
      <div className="grid grid-cols-2 divide-y sm:grid-cols-4 sm:divide-x sm:divide-y-0 divide-[var(--border-subtle)] rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)]">
        <div className="px-4 py-3">
          <p className="text-xs text-[var(--text-secondary)]">Pending Approvals</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {pendingStudents.length}
          </p>
        </div>
        <div className="px-4 py-3">
          <p className="text-xs text-[var(--text-secondary)]">Total Students</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {students.length}
          </p>
        </div>
        <div className="px-4 py-3">
          <p className="text-xs text-[var(--text-secondary)]">Active Accounts</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {users.filter((u) => u.active).length}
          </p>
        </div>
        <div className="px-4 py-3">
          <p className="text-xs text-[var(--text-secondary)]">Active Wardens</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {activeWardenCount}
          </p>
        </div>
      </div>

      {/* Navigation Tabs */}
      <div className="flex flex-wrap gap-2 border-b border-[var(--border-subtle)] pb-2">
        {(
          [
            { key: "pending", label: `Pending Approvals (${pendingStudents.length})` },
            { key: "students", label: `Registered Students (${students.length})` },
            { key: "accounts", label: `All User Accounts (${users.length})` },
          ] as { key: TabKey; label: string }[]
        ).map((tab) => (
          <button
            key={tab.key}
            type="button"
            onClick={() => setActiveTab(tab.key)}
            className={`rounded-lg px-3.5 py-1.5 text-sm font-medium cursor-pointer transition-colors ${
              activeTab === tab.key
                ? "bg-[var(--brand-primary)] text-white"
                : "text-[var(--text-secondary)] hover:bg-[var(--bg-hover)] hover:text-[var(--text-primary)]"
            }`}
          >
            {tab.label}
          </button>
        ))}
      </div>

      {activeTab === "pending" && (
        <DataTable
          columns={pendingColumns}
          data={pendingStudents}
          rowKey={(r) => r.student.studentId}
          loading={loading}
          emptyTitle="No pending student registrations"
          emptyDescription="New student sign-ups awaiting Warden review will appear here."
        />
      )}

      {activeTab === "students" && (
        <div className="space-y-4">
          <div className="grid grid-cols-1 gap-3 sm:grid-cols-3">
            <Input
              label="Search students"
              placeholder="Name, roll number, student ID..."
              value={studentQuery}
              onChange={(e) => setStudentQuery(e.target.value)}
            />
            <Select
              label="Approval status"
              value={approvalFilter}
              onChange={(e) => setApprovalFilter(e.target.value)}
              options={[
                { value: "all", label: "All statuses" },
                { value: "Approved", label: "Approved" },
                { value: "Pending", label: "Pending" },
                { value: "Rejected", label: "Rejected" },
              ]}
            />
          </div>
          <DataTable
            columns={studentColumns}
            data={filteredStudents}
            rowKey={(r) => r.student.studentId}
            loading={loading}
            emptyTitle="No matching students"
            emptyDescription="Adjust your search or approval status filter."
          />
        </div>
      )}

      {activeTab === "accounts" && (
        <div className="space-y-4">
          <div className="grid grid-cols-1 gap-3 sm:grid-cols-3">
            <Input
              label="Search accounts"
              placeholder="Name or user ID..."
              value={accountQuery}
              onChange={(e) => setAccountQuery(e.target.value)}
            />
            <Select
              label="Role"
              value={accountRoleFilter}
              onChange={(e) => setAccountRoleFilter(e.target.value)}
              options={[
                { value: "all", label: "All roles" },
                { value: "Student", label: "Students" },
                { value: "Warden", label: "Wardens" },
              ]}
            />
          </div>
          <DataTable
            columns={userColumns}
            data={filteredUsers}
            rowKey={(u) => u.userId}
            loading={loading}
            emptyTitle="No matching accounts"
            emptyDescription="No accounts match the selected filter."
          />
        </div>
      )}

      {/* Approve Student Modal */}
      <Modal
        open={approveTarget !== null}
        title="Approve Student Registration"
        onClose={() => !submittingApproval && setApproveTarget(null)}
      >
        {approveTarget && (
          <div className="space-y-4">
            <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface-muted)] px-3.5 py-2.5 text-sm">
              <p className="font-medium text-[var(--text-heading)]">
                {approveTarget.user?.name} ({approveTarget.student.studentId})
              </p>
              <p className="text-xs text-[var(--text-secondary)]">
                Roll No. {approveTarget.student.rollNumber}
                {approveTarget.student.preferredRoomId
                  ? ` • Preferred Room: ${approveTarget.student.preferredRoomId}`
                  : ""}
              </p>
            </div>
            <Select
              label="Room Allocation (Optional)"
              value={selectedRoomId}
              onChange={(e) => setSelectedRoomId(e.target.value)}
              options={roomSelectOptions}
            />
            <p className="text-xs text-[var(--text-secondary)]">
              Only active rooms with available beds are listed. If allocation fails, the student approval is not saved partially.
            </p>
            <div className="flex justify-end gap-2 pt-2">
              <Button
                variant="secondary"
                disabled={submittingApproval}
                onClick={() => setApproveTarget(null)}
              >
                Cancel
              </Button>
              <Button loading={submittingApproval} onClick={() => void handleConfirmApprove()}>
                Approve Registration
              </Button>
            </div>
          </div>
        )}
      </Modal>

      {/* Reject Student Confirmation */}
      <ConfirmationDialog
        open={rejectTarget !== null}
        title="Reject Student Registration?"
        message={
          rejectTarget
            ? `Reject registration for ${rejectTarget.user?.name ?? rejectTarget.student.studentId} (${rejectTarget.student.rollNumber})? Rejected accounts cannot sign in.`
            : ""
        }
        confirmLabel="Reject Registration"
        danger
        loading={submittingReject}
        onConfirm={() => void handleConfirmReject()}
        onCancel={() => !submittingReject && setRejectTarget(null)}
      />

      {/* Student Detail Modal */}
      <Modal
        open={detailTarget !== null}
        title="Student & Account Details"
        onClose={() => setDetailTarget(null)}
      >
        {detailTarget && (
          <dl className="divide-y divide-[var(--border-subtle)] text-sm">
            <div className="flex justify-between py-2">
              <dt className="text-[var(--text-secondary)]">Full Name</dt>
              <dd className="font-medium text-[var(--text-heading)]">
                {detailTarget.user?.name ?? "—"}
              </dd>
            </div>
            <div className="flex justify-between py-2">
              <dt className="text-[var(--text-secondary)]">Student ID</dt>
              <dd className="font-medium text-[var(--text-heading)]">
                {detailTarget.student.studentId}
              </dd>
            </div>
            <div className="flex justify-between py-2">
              <dt className="text-[var(--text-secondary)]">User ID</dt>
              <dd className="text-[var(--text-primary)]">{detailTarget.student.userId}</dd>
            </div>
            <div className="flex justify-between py-2">
              <dt className="text-[var(--text-secondary)]">Roll Number</dt>
              <dd className="text-[var(--text-primary)]">{detailTarget.student.rollNumber}</dd>
            </div>
            <div className="flex justify-between py-2">
              <dt className="text-[var(--text-secondary)]">Preferred Room</dt>
              <dd className="text-[var(--text-primary)]">
                {detailTarget.student.preferredRoomId || "None specified"}
              </dd>
            </div>
            <div className="flex justify-between py-2">
              <dt className="text-[var(--text-secondary)]">Current Room</dt>
              <dd className="text-[var(--text-primary)]">{detailTarget.allocatedRoomLabel}</dd>
            </div>
            <div className="flex justify-between py-2">
              <dt className="text-[var(--text-secondary)]">Approval</dt>
              <dd>{detailTarget.user?.approvalStatus ?? "—"}</dd>
            </div>
            <div className="flex justify-between py-2">
              <dt className="text-[var(--text-secondary)]">Account Active</dt>
              <dd>{detailTarget.user?.active ? "Active" : "Inactive"}</dd>
            </div>
            <div className="flex justify-between py-2">
              <dt className="text-[var(--text-secondary)]">Registered</dt>
              <dd>{detailTarget.user ? formatDateTimeIST(detailTarget.user.createdAt) : "—"}</dd>
            </div>
          </dl>
        )}
      </Modal>

      {/* Activate / Deactivate Confirmation */}
      <ConfirmationDialog
        open={activeToggleTarget !== null}
        title={
          activeToggleTarget?.nextActive
            ? "Activate User Account?"
            : "Deactivate User Account?"
        }
        message={
          activeToggleTarget
            ? activeToggleTarget.nextActive
              ? `Restore sign-in access for ${activeToggleTarget.user.name} (${activeToggleTarget.user.userId})?`
              : `Deactivate ${activeToggleTarget.user.name} (${activeToggleTarget.user.userId})?${
                  activeToggleTarget.user.userId === currentUser?.userId
                    ? " Note: you are modifying your own account."
                    : ""
                } Active sessions for this account will be revoked immediately.`
            : ""
        }
        confirmLabel={activeToggleTarget?.nextActive ? "Activate" : "Deactivate"}
        danger={!activeToggleTarget?.nextActive}
        loading={togglingActive}
        onConfirm={() => void handleConfirmActiveToggle()}
        onCancel={() => !togglingActive && setActiveToggleTarget(null)}
      />

      {/* Create Additional Warden Modal */}
      <Modal
        open={createWardenOpen}
        title="Create Warden Account"
        onClose={() => !creatingWarden && setCreateWardenOpen(false)}
      >
        <form onSubmit={(e) => void handleCreateWarden(e)} className="space-y-4">
          {createWardenError && (
            <AlertBanner variant="danger" message={createWardenError} />
          )}
          <Input
            label="Full Name"
            required
            value={wardenName}
            onChange={(e) => setWardenName(e.target.value)}
            placeholder="e.g., Prof. R. Verma"
          />
          <Input
            label="Temporary Password"
            type="password"
            required
            value={wardenPassword}
            onChange={(e) => setWardenPassword(e.target.value)}
            placeholder="At least 8 characters"
            hint="Exact characters, including leading or trailing spaces, are preserved."
          />
          <div className="flex justify-end gap-2 pt-2">
            <Button
              type="button"
              variant="secondary"
              disabled={creatingWarden}
              onClick={() => setCreateWardenOpen(false)}
            >
              Cancel
            </Button>
            <Button type="submit" loading={creatingWarden}>
              Create Warden
            </Button>
          </div>
        </form>
      </Modal>
    </div>
  );
}
