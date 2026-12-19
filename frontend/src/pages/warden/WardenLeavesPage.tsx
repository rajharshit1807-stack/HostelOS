import { useCallback, useEffect, useMemo, useState, type FormEvent } from "react";
import { ApiError } from "../../api/client";
import { decideLeaveRequest, listLeaves, type LeaveStatus } from "../../api/leaves";
import { listBlocks, listWardenRooms } from "../../api/rooms";
import { listStudents, listUsers } from "../../api/users";
import {
  AlertBanner,
  Badge,
  Button,
  DataTable,
  Modal,
  Select,
  Textarea,
  type TableColumn,
} from "../../components/ui";
import { useToast } from "../../context/ToastContext";
import type {
  HostelBlockDto,
  LeaveRequestDto,
  PublicUserView,
  RoomWardenDto,
  StudentProfile,
} from "../../types/api";
import { formatDateTimeIST, formatDateTimeRangeIST } from "../../utils/format";

type TabKey = "pending" | "active" | "approved" | "history";

function leaveBadgeVariant(
  status: string
): "warning" | "success" | "danger" | "neutral" {
  if (status === "Pending") return "warning";
  if (status === "Approved") return "success";
  if (status === "Rejected") return "danger";
  return "neutral";
}

export function WardenLeavesPage() {
  const { showToast } = useToast();

  const [activeTab, setActiveTab] = useState<TabKey>("pending");
  const [loading, setLoading] = useState(true);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);

  const [pendingLeaves, setPendingLeaves] = useState<LeaveRequestDto[]>([]);
  const [activeLeaves, setActiveLeaves] = useState<LeaveRequestDto[]>([]);
  const [allLeaves, setAllLeaves] = useState<LeaveRequestDto[]>([]);
  const [historyStatusFilter, setHistoryStatusFilter] = useState<LeaveStatus | "">("");

  const [students, setStudents] = useState<StudentProfile[]>([]);
  const [users, setUsers] = useState<PublicUserView[]>([]);
  const [rooms, setRooms] = useState<RoomWardenDto[]>([]);
  const [blocks, setBlocks] = useState<HostelBlockDto[]>([]);

  // Approve / Reject dialogs
  const [approveTarget, setApproveTarget] = useState<LeaveRequestDto | null>(null);
  const [approveNote, setApproveNote] = useState("");
  const [rejectTarget, setRejectTarget] = useState<LeaveRequestDto | null>(null);
  const [rejectNote, setRejectNote] = useState("");
  const [submittingDecision, setSubmittingDecision] = useState(false);

  const loadAll = useCallback(async () => {
    setLoading(true);
    setErrorMsg(null);
    try {
      const [pending, active, all, stuList, userList, roomList, blockList] = await Promise.all([
        listLeaves({ scope: "pending" }),
        listLeaves({ scope: "active" }),
        listLeaves({ scope: "all" }),
        listStudents("all"),
        listUsers(),
        listWardenRooms(),
        listBlocks(),
      ]);
      setPendingLeaves(pending);
      setActiveLeaves(active);
      setAllLeaves(all);
      setStudents(stuList);
      setUsers(userList);
      setRooms(roomList);
      setBlocks(blockList);
    } catch (err) {
      setErrorMsg(err instanceof ApiError ? err.message : "Failed to load leave applications.");
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    void loadAll();
  }, [loadAll]);

  const studentInfoMap = useMemo(() => {
    const userById = new Map<string, PublicUserView>();
    for (const u of users) userById.set(u.userId, u);
    const blockById = new Map<string, string>();
    for (const b of blocks) blockById.set(b.blockId, b.name);
    const roomByStudentId = new Map<string, string>();
    for (const r of rooms) {
      const bName = blockById.get(r.blockId) ?? r.blockId;
      for (const sid of r.occupantIds) {
        roomByStudentId.set(sid, `${bName} — Room ${r.roomNumber}`);
      }
    }
    const map = new Map<
      string,
      { name: string; rollNumber: string; roomLabel: string }
    >();
    for (const s of students) {
      map.set(s.studentId, {
        name: userById.get(s.userId)?.name ?? s.studentId,
        rollNumber: s.rollNumber,
        roomLabel: roomByStudentId.get(s.studentId) ?? "Unallocated",
      });
    }
    return map;
  }, [students, users, rooms, blocks]);

  const nowEpoch = Math.floor(Date.now() / 1000);
  const futureApprovedLeaves = useMemo(
    () =>
      allLeaves.filter(
        (l) => l.status === "Approved" && l.departureAt > nowEpoch
      ),
    [allLeaves, nowEpoch]
  );

  const filteredHistory = useMemo(() => {
    if (!historyStatusFilter) return allLeaves;
    return allLeaves.filter((l) => l.status === historyStatusFilter);
  }, [allLeaves, historyStatusFilter]);

  const handleConfirmApprove = async (e: FormEvent) => {
    e.preventDefault();
    if (!approveTarget) return;
    setSubmittingDecision(true);
    try {
      const res = await decideLeaveRequest(approveTarget.leaveId, {
        approve: true,
        note: approveNote.trim() || undefined,
      });
      showToast(res.message, "success");
      setApproveTarget(null);
      setApproveNote("");
      await loadAll();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not approve leave.", "error");
    } finally {
      setSubmittingDecision(false);
    }
  };

  const handleConfirmReject = async (e: FormEvent) => {
    e.preventDefault();
    if (!rejectTarget) return;
    if (!rejectNote.trim()) {
      showToast("A non-empty rejection reason is required.", "error");
      return;
    }
    setSubmittingDecision(true);
    try {
      const res = await decideLeaveRequest(rejectTarget.leaveId, {
        approve: false,
        note: rejectNote.trim(),
      });
      showToast(res.message, "info");
      setRejectTarget(null);
      setRejectNote("");
      await loadAll();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not reject leave.", "error");
    } finally {
      setSubmittingDecision(false);
    }
  };

  const buildColumns = (isPendingQueue: boolean): TableColumn<LeaveRequestDto>[] => {
    const cols: TableColumn<LeaveRequestDto>[] = [];
    if (isPendingQueue) {
      cols.push({
        key: "order",
        header: "#",
        render: (l) => (
          <span className="text-xs font-semibold text-[var(--text-secondary)]">
            {pendingLeaves.indexOf(l) + 1}
          </span>
        ),
      });
    }
    cols.push(
      {
        key: "student",
        header: "Student & Room",
        render: (l) => {
          const info = studentInfoMap.get(l.studentId);
          return (
            <div>
              <p className="font-medium text-[var(--text-heading)]">
                {info ? info.name : l.studentId}
              </p>
              <p className="text-xs text-[var(--text-secondary)]">
                {info ? `Roll ${info.rollNumber} • ${info.roomLabel}` : l.leaveId}
              </p>
            </div>
          );
        },
      },
      {
        key: "dates",
        header: "Leave Period (IST)",
        render: (l) => (
          <div className="text-xs space-y-0.5">
            <p className="text-[var(--text-primary)]">From: {formatDateTimeIST(l.departureAt)}</p>
            <p className="text-[var(--text-secondary)]">To: {formatDateTimeIST(l.returnAt)}</p>
          </div>
        ),
      },
      {
        key: "reason",
        header: "Reason",
        render: (l) => <span className="text-sm text-[var(--text-primary)]">{l.reason}</span>,
      },
      {
        key: "submitted",
        header: "Submitted (IST)",
        render: (l) => (
          <span className="text-xs text-[var(--text-secondary)]">
            {formatDateTimeIST(l.createdAt)}
          </span>
        ),
      },
      {
        key: "status",
        header: isPendingQueue ? "Decision" : "Status",
        className: isPendingQueue ? "text-right" : "",
        render: (l) => {
          if (isPendingQueue) {
            return (
              <div className="flex justify-end gap-2">
                <Button
                  size="sm"
                  onClick={() => {
                    setApproveTarget(l);
                    setApproveNote("");
                  }}
                >
                  Approve
                </Button>
                <Button
                  size="sm"
                  variant="danger"
                  onClick={() => {
                    setRejectTarget(l);
                    setRejectNote("");
                  }}
                >
                  Reject
                </Button>
              </div>
            );
          }
          const isFuture = l.status === "Approved" && l.departureAt > nowEpoch;
          const isCurrent =
            l.status === "Approved" && l.departureAt <= nowEpoch && nowEpoch < l.returnAt;
          return (
            <div className="space-y-1">
              <div className="flex flex-wrap gap-1">
                <Badge variant={leaveBadgeVariant(l.status)}>{l.status}</Badge>
                {isCurrent && <Badge variant="info">Currently Away</Badge>}
                {isFuture && <Badge variant="neutral">Upcoming</Badge>}
              </div>
              {l.decisionNote && (
                <p className="text-xs text-[var(--text-secondary)]">Note: {l.decisionNote}</p>
              )}
            </div>
          );
        },
      }
    );
    return cols;
  };

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-[var(--border-subtle)] pb-4">
        <div>
          <h2 className="text-xl font-semibold text-[var(--text-heading)]">Leave Review</h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Review pending student leave requests in FIFO submission order and distinguish active absences from future approved leave.
          </p>
        </div>
        <Button variant="secondary" size="sm" onClick={() => void loadAll()}>
          Refresh
        </Button>
      </div>

      {errorMsg && <AlertBanner variant="danger" title="Error loading leaves" message={errorMsg} />}

      {/* Summary Strip */}
      <div className="grid grid-cols-2 divide-y sm:grid-cols-4 sm:divide-x sm:divide-y-0 divide-[var(--border-subtle)] rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)]">
        <div className="px-4 py-3">
          <p className="text-xs text-[var(--text-secondary)]">Pending Queue</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {pendingLeaves.length}
          </p>
        </div>
        <div className="px-4 py-3">
          <p className="text-xs text-[var(--text-secondary)]">Currently on Leave</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {activeLeaves.length}
          </p>
        </div>
        <div className="px-4 py-3">
          <p className="text-xs text-[var(--text-secondary)]">Upcoming Approved</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {futureApprovedLeaves.length}
          </p>
        </div>
        <div className="px-4 py-3">
          <p className="text-xs text-[var(--text-secondary)]">Total Applications</p>
          <p className="mt-0.5 text-lg font-semibold text-[var(--text-heading)]">
            {allLeaves.length}
          </p>
        </div>
      </div>

      {/* Tabs */}
      <div className="flex flex-wrap gap-2 border-b border-[var(--border-subtle)] pb-2">
        {(
          [
            { key: "pending", label: `Pending Queue (${pendingLeaves.length})` },
            { key: "active", label: `Currently on Leave (${activeLeaves.length})` },
            { key: "approved", label: `Upcoming Approved (${futureApprovedLeaves.length})` },
            { key: "history", label: `All History (${allLeaves.length})` },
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
        <div className="space-y-2">
          <p className="text-xs text-[var(--text-secondary)]">
            Ordered exactly as returned by the backend FIFO pending queue. Edits by students preserve their original submission position.
          </p>
          <DataTable
            columns={buildColumns(true)}
            data={pendingLeaves}
            rowKey={(l) => l.leaveId}
            loading={loading}
            emptyTitle="No pending leave requests"
            emptyDescription="All submitted student leave applications have been decided."
          />
        </div>
      )}

      {activeTab === "active" && (
        <DataTable
          columns={buildColumns(false)}
          data={activeLeaves}
          rowKey={(l) => l.leaveId}
          loading={loading}
          emptyTitle="No students currently on scheduled leave"
          emptyDescription="Students whose approved leave window covers the current time appear here."
        />
      )}

      {activeTab === "approved" && (
        <DataTable
          columns={buildColumns(false)}
          data={futureApprovedLeaves}
          rowKey={(l) => l.leaveId}
          loading={loading}
          emptyTitle="No upcoming approved leave"
          emptyDescription="Approved applications whose departure time is still in the future appear here."
        />
      )}

      {activeTab === "history" && (
        <div className="space-y-4">
          <div className="max-w-xs">
            <Select
              label="Filter by status"
              value={historyStatusFilter}
              onChange={(e) => setHistoryStatusFilter(e.target.value as LeaveStatus | "")}
              options={[
                { value: "", label: "All statuses" },
                { value: "Pending", label: "Pending" },
                { value: "Approved", label: "Approved" },
                { value: "Rejected", label: "Rejected" },
                { value: "Cancelled", label: "Cancelled" },
              ]}
            />
          </div>
          <DataTable
            columns={buildColumns(false)}
            data={filteredHistory}
            rowKey={(l) => l.leaveId}
            loading={loading}
            emptyTitle="No matching leave records"
            emptyDescription="No leave applications match the selected status filter."
          />
        </div>
      )}

      {/* Approve Modal */}
      <Modal
        open={approveTarget !== null}
        title={approveTarget ? `Approve Leave — ${approveTarget.leaveId}` : "Approve Leave"}
        onClose={() => !submittingDecision && setApproveTarget(null)}
      >
        {approveTarget && (
          <form onSubmit={(e) => void handleConfirmApprove(e)} className="space-y-4">
            <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface-muted)] px-3.5 py-2.5 text-xs space-y-1">
              <p className="text-sm font-medium text-[var(--text-heading)]">
                {studentInfoMap.get(approveTarget.studentId)?.name ?? approveTarget.studentId}
              </p>
              <p className="text-[var(--text-secondary)]">
                {formatDateTimeRangeIST(approveTarget.departureAt, approveTarget.returnAt)}
              </p>
              <p className="text-[var(--text-primary)]">{approveTarget.reason}</p>
            </div>
            <Textarea
              label="Approval Note (Optional)"
              value={approveNote}
              onChange={(e) => setApproveNote(e.target.value)}
              placeholder="Optional remark for the student..."
            />
            <p className="text-xs text-[var(--text-secondary)]">
              Meals whose service time falls in this leave window (approved before cutoff) will automatically exclude this resident from live demand.
            </p>
            <div className="flex justify-end gap-2">
              <Button
                type="button"
                variant="secondary"
                disabled={submittingDecision}
                onClick={() => setApproveTarget(null)}
              >
                Cancel
              </Button>
              <Button type="submit" loading={submittingDecision}>
                Confirm Approval
              </Button>
            </div>
          </form>
        )}
      </Modal>

      {/* Reject Modal (Mandatory Reason) */}
      <Modal
        open={rejectTarget !== null}
        title={rejectTarget ? `Reject Leave — ${rejectTarget.leaveId}` : "Reject Leave"}
        onClose={() => !submittingDecision && setRejectTarget(null)}
      >
        {rejectTarget && (
          <form onSubmit={(e) => void handleConfirmReject(e)} className="space-y-4">
            <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface-muted)] px-3.5 py-2.5 text-xs space-y-1">
              <p className="text-sm font-medium text-[var(--text-heading)]">
                {studentInfoMap.get(rejectTarget.studentId)?.name ?? rejectTarget.studentId}
              </p>
              <p className="text-[var(--text-secondary)]">
                {formatDateTimeRangeIST(rejectTarget.departureAt, rejectTarget.returnAt)}
              </p>
              <p className="text-[var(--text-primary)]">{rejectTarget.reason}</p>
            </div>
            <Textarea
              label="Rejection Reason (Required)"
              required
              value={rejectNote}
              onChange={(e) => setRejectNote(e.target.value)}
              placeholder="Explain why this leave application cannot be approved..."
            />
            <div className="flex justify-end gap-2">
              <Button
                type="button"
                variant="secondary"
                disabled={submittingDecision}
                onClick={() => setRejectTarget(null)}
              >
                Cancel
              </Button>
              <Button type="submit" variant="danger" loading={submittingDecision}>
                Reject Leave
              </Button>
            </div>
          </form>
        )}
      </Modal>
    </div>
  );
}
