import { useCallback, useEffect, useMemo, useState, type FormEvent } from "react";
import { RotateCcw } from "lucide-react";
import { ApiError } from "../../api/client";
import {
  getComplaintDetail,
  getPrioritizedComplaints,
  listComplaints,
  overrideComplaintPriority,
  undoLastComplaintStatusChange,
  updateComplaintStatus,
  type ComplaintPriority,
} from "../../api/complaints";
import {
  ComplaintDetailContent,
  deadlineBadgeVariant,
  priorityBadgeVariant,
  statusBadgeVariant,
} from "../../components/complaints/ComplaintDetailView";
import {
  AlertBanner,
  Badge,
  Button,
  DataTable,
  Input,
  Modal,
  Select,
  Textarea,
  type TableColumn,
} from "../../components/ui";
import { useToast } from "../../context/ToastContext";
import type { ComplaintDto, ComplaintEventDto } from "../../types/api";
import { formatDateTimeIST, formatDurationSeconds } from "../../utils/format";

type ViewMode = "queue" | "all";

export function WardenComplaintsPage() {
  const { showToast } = useToast();

  const [viewMode, setViewMode] = useState<ViewMode>("queue");
  const [loading, setLoading] = useState(true);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);

  const [queuePending, setQueuePending] = useState<ComplaintDto[]>([]);
  const [queueInProgress, setQueueInProgress] = useState<ComplaintDto[]>([]);
  const [allComplaints, setAllComplaints] = useState<ComplaintDto[]>([]);

  // Filters for "All Complaints" view
  const [searchQuery, setSearchQuery] = useState("");
  const [categoryFilter, setCategoryFilter] = useState("");
  const [priorityFilter, setPriorityFilter] = useState("");
  const [statusFilter, setStatusFilter] = useState("");
  const [deadlineFilter, setDeadlineFilter] = useState("");

  // Track which row is currently updating status directly from the table
  const [busyComplaintId, setBusyComplaintId] = useState<string | null>(null);

  // Complaint Details & History modal (opened by clicking complaint ID or row)
  const [detailData, setDetailData] = useState<{
    complaint: ComplaintDto;
    history: ComplaintEventDto[];
  } | null>(null);
  const [loadingDetail, setLoadingDetail] = useState(false);

  // Quick "Mark as Resolved" dialog with mandatory resolution notes
  const [resolveTarget, setResolveTarget] = useState<ComplaintDto | null>(null);
  const [resolutionNotes, setResolutionNotes] = useState("");
  const [resolving, setResolving] = useState(false);

  // Priority Override dialog (also accessible from detail modal)
  const [priorityTarget, setPriorityTarget] = useState<ComplaintDto | null>(null);
  const [overridePriority, setOverridePriority] = useState<ComplaintPriority>("P1");
  const [overrideReason, setOverrideReason] = useState("");
  const [updatingPriority, setUpdatingPriority] = useState(false);

  // Undo dialog
  const [undoOpen, setUndoOpen] = useState(false);
  const [undoReason, setUndoReason] = useState("");
  const [undoing, setUndoing] = useState(false);

  const loadData = useCallback(async () => {
    setLoading(true);
    setErrorMsg(null);
    try {
      const [prioritized, filtered] = await Promise.all([
        getPrioritizedComplaints(),
        listComplaints({
          category: categoryFilter || undefined,
          priority: priorityFilter || undefined,
          status: statusFilter || undefined,
          deadlineState: deadlineFilter || undefined,
        }),
      ]);
      setQueuePending(prioritized.pending);
      setQueueInProgress(prioritized.inProgress);
      setAllComplaints(filtered);
    } catch (err) {
      setErrorMsg(err instanceof ApiError ? err.message : "Failed to load complaints.");
    } finally {
      setLoading(false);
    }
  }, [categoryFilter, priorityFilter, statusFilter, deadlineFilter]);

  useEffect(() => {
    void loadData();
  }, [loadData]);

  const filteredAllComplaints = useMemo(() => {
    const q = searchQuery.trim().toLowerCase();
    if (!q) return allComplaints;
    return allComplaints.filter(
      (c) =>
        c.complaintId.toLowerCase().includes(q) ||
        c.studentId.toLowerCase().includes(q) ||
        c.roomNumber.toLowerCase().includes(q) ||
        c.issue.toLowerCase().includes(q) ||
        c.description.toLowerCase().includes(q)
    );
  }, [allComplaints, searchQuery]);

  const openComplaintDetail = async (complaintId: string) => {
    setLoadingDetail(true);
    try {
      const res = await getComplaintDetail(complaintId);
      setDetailData(res);
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not load complaint details.", "error");
    } finally {
      setLoadingDetail(false);
    }
  };

  const handleStartWork = async (complaint: ComplaintDto) => {
    setBusyComplaintId(complaint.complaintId);
    try {
      const res = await updateComplaintStatus(complaint.complaintId, {
        status: "In Progress",
      });
      showToast(`${complaint.complaintId}: ${res.message}`, "success");
      await loadData();
      if (detailData?.complaint.complaintId === complaint.complaintId) {
        const refreshed = await getComplaintDetail(complaint.complaintId);
        setDetailData(refreshed);
      }
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Failed to start work on complaint.", "error");
    } finally {
      setBusyComplaintId(null);
    }
  };

  const openResolveDialog = (complaint: ComplaintDto) => {
    setResolveTarget(complaint);
    setResolutionNotes("");
  };

  const handleResolveSubmit = async (e: FormEvent) => {
    e.preventDefault();
    if (!resolveTarget) return;
    if (!resolutionNotes.trim()) {
      showToast("Resolution notes are required to mark a complaint as resolved.", "error");
      return;
    }
    setResolving(true);
    try {
      const res = await updateComplaintStatus(resolveTarget.complaintId, {
        status: "Resolved",
        resolutionNotes: resolutionNotes.trim(),
      });
      showToast(`${resolveTarget.complaintId}: ${res.message}`, "success");
      const targetId = resolveTarget.complaintId;
      setResolveTarget(null);
      setResolutionNotes("");
      await loadData();
      if (detailData?.complaint.complaintId === targetId) {
        const refreshed = await getComplaintDetail(targetId);
        setDetailData(refreshed);
      }
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not resolve complaint.", "error");
    } finally {
      setResolving(false);
    }
  };

  const openPriorityDialog = (complaint: ComplaintDto) => {
    setPriorityTarget(complaint);
    setOverridePriority(complaint.priority);
    setOverrideReason("");
  };

  const handlePrioritySubmit = async (e: FormEvent) => {
    e.preventDefault();
    if (!priorityTarget) return;
    if (priorityTarget.safetyHazard) {
      showToast("Active safety hazards must remain P1.", "error");
      return;
    }
    if (!overrideReason.trim()) {
      showToast("A meaningful reason is required to override priority.", "error");
      return;
    }
    setUpdatingPriority(true);
    try {
      const res = await overrideComplaintPriority(priorityTarget.complaintId, {
        priority: overridePriority,
        reason: overrideReason.trim(),
      });
      showToast(res.message, "success");
      const targetId = priorityTarget.complaintId;
      setPriorityTarget(null);
      setOverrideReason("");
      await loadData();
      if (detailData?.complaint.complaintId === targetId) {
        const refreshed = await getComplaintDetail(targetId);
        setDetailData(refreshed);
      }
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Priority override failed.", "error");
    } finally {
      setUpdatingPriority(false);
    }
  };

  const handleUndoSubmit = async (e: FormEvent) => {
    e.preventDefault();
    if (!undoReason.trim()) {
      showToast("Please provide a reason for undoing the latest status change.", "error");
      return;
    }
    setUndoing(true);
    try {
      const res = await undoLastComplaintStatusChange(undoReason.trim());
      showToast(`${res.message} (${res.undoneComplaintId})`, "success");
      setUndoOpen(false);
      setUndoReason("");
      await loadData();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Undo failed.", "error");
    } finally {
      setUndoing(false);
    }
  };

  const buildColumns = (showQueueOrder: boolean): TableColumn<ComplaintDto>[] => {
    const cols: TableColumn<ComplaintDto>[] = [];
    if (showQueueOrder) {
      cols.push({
        key: "order",
        header: "#",
        render: (c) => {
          const idx =
            c.status === "Pending"
              ? queuePending.indexOf(c) + 1
              : queueInProgress.indexOf(c) + 1;
          return (
            <span className="text-xs font-semibold text-[var(--text-secondary)]">
              {idx > 0 ? idx : "—"}
            </span>
          );
        },
      });
    }
    cols.push(
      {
        key: "id",
        header: "Complaint",
        render: (c) => (
          <div>
            <button
              type="button"
              onClick={(e) => {
                e.stopPropagation();
                void openComplaintDetail(c.complaintId);
              }}
              className="font-semibold text-[var(--brand-primary)] hover:underline cursor-pointer"
            >
              {c.complaintId}
            </button>
            <p className="text-xs text-[var(--text-secondary)]">
              {c.studentId} • {c.roomNumber}
            </p>
          </div>
        ),
      },
      {
        key: "issue",
        header: "Category & Issue",
        render: (c) => (
          <div>
            <p className="font-medium text-[var(--text-primary)]">
              {c.category}: {c.issue}
            </p>
            <p className="line-clamp-1 text-xs text-[var(--text-secondary)]">{c.description}</p>
          </div>
        ),
      },
      {
        key: "priority",
        header: "Priority",
        render: (c) => (
          <div className="flex flex-wrap items-center gap-1">
            <Badge variant={priorityBadgeVariant(c.priority)}>{c.priority}</Badge>
            {c.safetyHazard && <Badge variant="danger">Safety Hazard</Badge>}
            {c.needsWardenReview && <Badge variant="warning">Review</Badge>}
          </div>
        ),
      },
      {
        key: "status",
        header: "Status",
        render: (c) => <Badge variant={statusBadgeVariant(c.status)}>{c.status}</Badge>,
      },
      {
        key: "deadline",
        header: "Deadline & Overdue",
        render: (c) => (
          <div>
            <Badge variant={deadlineBadgeVariant(c.deadlineState)}>
              {c.deadlineState}
              {c.escalated && c.overdueSeconds > 0
                ? ` • +${formatDurationSeconds(c.overdueSeconds)}`
                : ""}
            </Badge>
            <p className="mt-1 text-xs text-[var(--text-secondary)]">
              {formatDateTimeIST(c.deadlineAt)}
            </p>
          </div>
        ),
      },
      {
        key: "actions",
        header: "Actions",
        className: "text-right",
        render: (c) => {
          if (c.status === "Resolved") {
            return (
              <span className="text-xs text-[var(--text-secondary)]">
                Resolved
              </span>
            );
          }
          const isBusy = busyComplaintId === c.complaintId;
          return (
            <div
              className="flex flex-wrap justify-end gap-1.5"
              onClick={(e) => e.stopPropagation()}
            >
              {c.status === "Pending" && (
                <Button
                  size="sm"
                  loading={isBusy}
                  disabled={busyComplaintId !== null}
                  onClick={() => void handleStartWork(c)}
                >
                  Start Work
                </Button>
              )}
              {c.status === "In Progress" && (
                <Button
                  size="sm"
                  disabled={busyComplaintId !== null}
                  onClick={() => openResolveDialog(c)}
                >
                  Mark as Resolved
                </Button>
              )}
              {!c.safetyHazard && (
                <Button
                  size="sm"
                  variant="secondary"
                  disabled={busyComplaintId !== null}
                  onClick={() => openPriorityDialog(c)}
                >
                  Priority
                </Button>
              )}
            </div>
          );
        },
      }
    );
    return cols;
  };

  const escalatedCount = useMemo(
    () => allComplaints.filter((c) => c.escalated && c.status !== "Resolved").length,
    [allComplaints]
  );

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-[var(--border-subtle)] pb-4">
        <div>
          <h2 className="text-xl font-semibold text-[var(--text-heading)]">Complaints Queue</h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Act directly on prioritised maintenance tickets, or click any complaint row for full details and history.
          </p>
        </div>
        <div className="flex flex-wrap items-center gap-2">
          <Button variant="secondary" size="sm" onClick={() => void loadData()}>
            Refresh
          </Button>
          <Button
            variant="secondary"
            size="sm"
            onClick={() => {
              setUndoReason("");
              setUndoOpen(true);
            }}
          >
            <RotateCcw className="h-4 w-4" aria-hidden="true" />
            Undo Last Status Change
          </Button>
        </div>
      </div>

      {errorMsg && <AlertBanner variant="danger" title="Error loading complaints" message={errorMsg} />}

      {escalatedCount > 0 && (
        <AlertBanner
          variant="warning"
          title={`${escalatedCount} escalated complaint${escalatedCount === 1 ? "" : "s"} overdue`}
          message="These active complaints have passed their target resolution deadline."
        />
      )}

      {/* View Switch */}
      <div className="flex flex-wrap gap-2 border-b border-[var(--border-subtle)] pb-2">
        <button
          type="button"
          onClick={() => setViewMode("queue")}
          className={`rounded-lg px-3.5 py-1.5 text-sm font-medium cursor-pointer transition-colors ${
            viewMode === "queue"
              ? "bg-[var(--brand-primary)] text-white"
              : "text-[var(--text-secondary)] hover:bg-[var(--bg-hover)] hover:text-[var(--text-primary)]"
          }`}
        >
          Prioritised Queue ({queuePending.length + queueInProgress.length})
        </button>
        <button
          type="button"
          onClick={() => setViewMode("all")}
          className={`rounded-lg px-3.5 py-1.5 text-sm font-medium cursor-pointer transition-colors ${
            viewMode === "all"
              ? "bg-[var(--brand-primary)] text-white"
              : "text-[var(--text-secondary)] hover:bg-[var(--bg-hover)] hover:text-[var(--text-primary)]"
          }`}
        >
          All Complaints ({allComplaints.length})
        </button>
      </div>

      {viewMode === "queue" ? (
        <div className="space-y-6">
          <section className="space-y-3">
            <div>
              <h3 className="text-base font-semibold text-[var(--text-heading)]">
                Pending — Prioritised Order ({queuePending.length})
              </h3>
              <p className="text-xs text-[var(--text-secondary)]">
                P1–P3 urgent items ordered by priority heap; routine P4 items ordered first-come, first-served. Click a row to view full history.
              </p>
            </div>
            <DataTable
              columns={buildColumns(true)}
              data={queuePending}
              rowKey={(c) => c.complaintId}
              loading={loading}
              onRowClick={(c) => void openComplaintDetail(c.complaintId)}
              emptyTitle="No pending complaints"
              emptyDescription="All submitted complaints have started work or been resolved."
            />
          </section>

          <section className="space-y-3">
            <h3 className="text-base font-semibold text-[var(--text-heading)]">
              In Progress ({queueInProgress.length})
            </h3>
            <DataTable
              columns={buildColumns(true)}
              data={queueInProgress}
              rowKey={(c) => c.complaintId}
              loading={loading}
              onRowClick={(c) => void openComplaintDetail(c.complaintId)}
              emptyTitle="No complaints currently in progress"
              emptyDescription="Click Start Work on a pending complaint once maintenance begins."
            />
          </section>
        </div>
      ) : (
        <div className="space-y-4">
          <div className="grid grid-cols-1 gap-3 sm:grid-cols-2 lg:grid-cols-5">
            <Input
              label="Search"
              placeholder="ID, student, room, issue..."
              value={searchQuery}
              onChange={(e) => setSearchQuery(e.target.value)}
            />
            <Select
              label="Category"
              value={categoryFilter}
              onChange={(e) => setCategoryFilter(e.target.value)}
              options={[
                { value: "", label: "All categories" },
                { value: "Electrical", label: "Electrical" },
                { value: "Plumbing", label: "Plumbing" },
                { value: "Furniture", label: "Furniture" },
                { value: "Cleaning", label: "Cleaning" },
              ]}
            />
            <Select
              label="Priority"
              value={priorityFilter}
              onChange={(e) => setPriorityFilter(e.target.value)}
              options={[
                { value: "", label: "All priorities" },
                { value: "P1", label: "P1" },
                { value: "P2", label: "P2" },
                { value: "P3", label: "P3" },
                { value: "P4", label: "P4" },
              ]}
            />
            <Select
              label="Status"
              value={statusFilter}
              onChange={(e) => setStatusFilter(e.target.value)}
              options={[
                { value: "", label: "All statuses" },
                { value: "Pending", label: "Pending" },
                { value: "In Progress", label: "In Progress" },
                { value: "Resolved", label: "Resolved" },
              ]}
            />
            <Select
              label="Deadline State"
              value={deadlineFilter}
              onChange={(e) => setDeadlineFilter(e.target.value)}
              options={[
                { value: "", label: "All states" },
                { value: "On Track", label: "On Track" },
                { value: "Warning", label: "Warning" },
                { value: "Escalated", label: "Escalated" },
                { value: "Resolved", label: "Resolved" },
              ]}
            />
          </div>

          <DataTable
            columns={buildColumns(false)}
            data={filteredAllComplaints}
            rowKey={(c) => c.complaintId}
            loading={loading}
            onRowClick={(c) => void openComplaintDetail(c.complaintId)}
            emptyTitle="No complaints found"
            emptyDescription="No complaints match your selected filters."
          />
        </div>
      )}

      {/* Complaint Details & History Modal */}
      <Modal
        open={detailData !== null || loadingDetail}
        size="xl"
        title={detailData ? `Complaint ${detailData.complaint.complaintId}` : "Loading Complaint..."}
        onClose={() => !loadingDetail && setDetailData(null)}
      >
        {detailData && (
          <div className="space-y-5">
            <ComplaintDetailContent
              complaint={detailData.complaint}
              history={detailData.history}
            />

            {detailData.complaint.status === "Resolved" ? (
              <AlertBanner
                variant="info"
                message="This complaint is resolved. Status and priority changes are locked to preserve historical SLA records."
              />
            ) : (
              <div className="flex flex-wrap items-center justify-between gap-3 border-t border-[var(--border-subtle)] pt-4">
                {detailData.complaint.safetyHazard ? (
                  <p className="text-xs font-medium text-[var(--status-warning)]">
                    Active safety hazards must remain P1 and cannot be downgraded.
                  </p>
                ) : (
                  <Button
                    size="sm"
                    variant="secondary"
                    onClick={() => openPriorityDialog(detailData.complaint)}
                  >
                    Override Priority
                  </Button>
                )}

                <div className="flex gap-2">
                  {detailData.complaint.status === "Pending" && (
                    <Button
                      size="sm"
                      loading={busyComplaintId === detailData.complaint.complaintId}
                      onClick={() => void handleStartWork(detailData.complaint)}
                    >
                      Start Work
                    </Button>
                  )}
                  {detailData.complaint.status === "In Progress" && (
                    <Button
                      size="sm"
                      onClick={() => openResolveDialog(detailData.complaint)}
                    >
                      Mark as Resolved
                    </Button>
                  )}
                </div>
              </div>
            )}
          </div>
        )}
      </Modal>

      {/* Mark as Resolved Dialog (Mandatory Resolution Notes) */}
      <Modal
        open={resolveTarget !== null}
        title={
          resolveTarget ? `Resolve Complaint ${resolveTarget.complaintId}` : "Resolve Complaint"
        }
        onClose={() => !resolving && setResolveTarget(null)}
      >
        {resolveTarget && (
          <form onSubmit={(e) => void handleResolveSubmit(e)} className="space-y-4">
            <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface-muted)] px-3.5 py-2.5 text-xs space-y-1">
              <p className="text-sm font-medium text-[var(--text-heading)]">
                {resolveTarget.category}: {resolveTarget.issue}
              </p>
              <p className="text-[var(--text-secondary)]">
                {resolveTarget.studentId} • {resolveTarget.roomNumber}
              </p>
            </div>
            <Textarea
              label="Resolution Notes (Required)"
              required
              value={resolutionNotes}
              onChange={(e) => setResolutionNotes(e.target.value)}
              placeholder="Describe the repair or action taken..."
            />
            <p className="text-xs text-[var(--text-secondary)]">
              Resolved complaints are permanently closed and cannot be reopened or undone.
            </p>
            <div className="flex justify-end gap-2">
              <Button
                type="button"
                variant="secondary"
                disabled={resolving}
                onClick={() => setResolveTarget(null)}
              >
                Cancel
              </Button>
              <Button type="submit" loading={resolving}>
                Confirm Resolution
              </Button>
            </div>
          </form>
        )}
      </Modal>

      {/* Priority Override Dialog */}
      <Modal
        open={priorityTarget !== null}
        title={
          priorityTarget ? `Override Priority — ${priorityTarget.complaintId}` : "Override Priority"
        }
        onClose={() => !updatingPriority && setPriorityTarget(null)}
      >
        {priorityTarget && (
          <form onSubmit={(e) => void handlePrioritySubmit(e)} className="space-y-4">
            {priorityTarget.safetyHazard ? (
              <AlertBanner
                variant="warning"
                message="Active safety hazards must remain P1 and cannot be downgraded."
              />
            ) : (
              <>
                <Select
                  label="Target Priority"
                  value={overridePriority}
                  onChange={(e) => setOverridePriority(e.target.value as ComplaintPriority)}
                  options={[
                    { value: "P1", label: "P1 (Critical — 1 hr)" },
                    { value: "P2", label: "P2 (High — 4 hrs)" },
                    { value: "P3", label: "P3 (Medium — 24 hrs)" },
                    { value: "P4", label: "P4 (Low — 24 hrs FIFO)" },
                  ]}
                />
                <Textarea
                  label="Mandatory Reason"
                  required
                  value={overrideReason}
                  onChange={(e) => setOverrideReason(e.target.value)}
                  placeholder="Explain why the priority is being changed..."
                />
              </>
            )}
            <div className="flex justify-end gap-2">
              <Button
                type="button"
                variant="secondary"
                disabled={updatingPriority}
                onClick={() => setPriorityTarget(null)}
              >
                Cancel
              </Button>
              {!priorityTarget.safetyHazard && (
                <Button type="submit" loading={updatingPriority}>
                  Save Priority
                </Button>
              )}
            </div>
          </form>
        )}
      </Modal>

      {/* Undo Latest Status Change Dialog */}
      <Modal
        open={undoOpen}
        title="Undo Latest Status Change"
        onClose={() => !undoing && setUndoOpen(false)}
      >
        <form onSubmit={(e) => void handleUndoSubmit(e)} className="space-y-4">
          <p className="text-sm text-[var(--text-secondary)]">
            Reverts the most recent eligible Pending → In Progress status transition recorded on the undo stack. Resolved complaints or items with later changes cannot be undone.
          </p>
          <Textarea
            label="Reason for Undo (Required)"
            required
            value={undoReason}
            onChange={(e) => setUndoReason(e.target.value)}
            placeholder="e.g., Marked In Progress by mistake"
          />
          <div className="flex justify-end gap-2">
            <Button
              type="button"
              variant="secondary"
              disabled={undoing}
              onClick={() => setUndoOpen(false)}
            >
              Cancel
            </Button>
            <Button type="submit" loading={undoing}>
              Confirm Undo
            </Button>
          </div>
        </form>
      </Modal>
    </div>
  );
}
