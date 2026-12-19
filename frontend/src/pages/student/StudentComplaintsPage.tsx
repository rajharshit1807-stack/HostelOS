import { useCallback, useEffect, useState, type FormEvent } from "react";
import { ApiError } from "../../api/client";
import {
  COMPLAINT_ISSUE_OPTIONS,
  OTHER_ISSUE_LABELS,
  getComplaintDetail,
  listComplaints,
  submitComplaint,
  type ComplaintCategory,
} from "../../api/complaints";
import { getMyRoom } from "../../api/rooms";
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

export function StudentComplaintsPage() {
  const { showToast } = useToast();

  const [loading, setLoading] = useState(true);
  const [hasRoom, setHasRoom] = useState(false);
  const [roomDisplay, setRoomDisplay] = useState("");
  const [complaints, setComplaints] = useState<ComplaintDto[]>([]);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);

  // Filters
  const [categoryFilter, setCategoryFilter] = useState("");
  const [priorityFilter, setPriorityFilter] = useState("");
  const [statusFilter, setStatusFilter] = useState("");
  const [deadlineFilter, setDeadlineFilter] = useState("");

  // Submission form (explicit category & issue selection required)
  const [category, setCategory] = useState<ComplaintCategory | "">("");
  const [selectedIssue, setSelectedIssue] = useState<string>("");
  const [customIssue, setCustomIssue] = useState("");
  const [description, setDescription] = useState("");
  const [submitting, setSubmitting] = useState(false);
  const [formError, setFormError] = useState<string | null>(null);
  const [latestSafetyInstructions, setLatestSafetyInstructions] = useState<string | null>(null);

  // Detail modal
  const [detailLoading, setDetailLoading] = useState(false);
  const [detailData, setDetailData] = useState<{
    complaint: ComplaintDto;
    history: ComplaintEventDto[];
  } | null>(null);

  const loadData = useCallback(async () => {
    setLoading(true);
    setErrorMsg(null);
    try {
      const [roomInfo, list] = await Promise.all([
        getMyRoom(),
        listComplaints({
          category: categoryFilter || undefined,
          priority: priorityFilter || undefined,
          status: statusFilter || undefined,
          deadlineState: deadlineFilter || undefined,
        }),
      ]);
      setHasRoom(roomInfo.hasRoom);
      setRoomDisplay(roomInfo.roomDisplay);
      setComplaints(list);
    } catch (err) {
      setErrorMsg(err instanceof ApiError ? err.message : "Failed to load complaints.");
    } finally {
      setLoading(false);
    }
  }, [categoryFilter, priorityFilter, statusFilter, deadlineFilter]);

  useEffect(() => {
    void loadData();
  }, [loadData]);

  const handleCategoryChange = (nextValue: string) => {
    setCategory(nextValue as ComplaintCategory | "");
    setSelectedIssue("");
    setCustomIssue("");
    setFormError(null);
  };

  const handleSubmitComplaint = async (e: FormEvent) => {
    e.preventDefault();
    setLatestSafetyInstructions(null);
    setFormError(null);

    if (!category) {
      setFormError("Please select a complaint category.");
      return;
    }
    if (!selectedIssue) {
      setFormError("Please select a specific issue before submitting.");
      return;
    }

    const effectiveIssue = selectedIssue === "__custom__" ? customIssue.trim() : selectedIssue;
    if (!effectiveIssue) {
      setFormError("Please describe the specific issue.");
      return;
    }
    if (!description.trim()) {
      setFormError("Please provide a complaint description.");
      return;
    }

    setSubmitting(true);
    try {
      const res = await submitComplaint({
        category,
        issue: effectiveIssue,
        description: description.trim(),
      });
      showToast(`Complaint ${res.complaintId} submitted.`, "success");
      if (res.complaint?.safetyInstructions) {
        setLatestSafetyInstructions(res.complaint.safetyInstructions);
      }
      // Reset entire form cleanly after successful submission
      setCategory("");
      setSelectedIssue("");
      setCustomIssue("");
      setDescription("");
      await loadData();
    } catch (err) {
      // Preserve form inputs (including description) when submission fails
      const msg = err instanceof ApiError ? err.message : "Could not submit complaint.";
      setFormError(msg);
      showToast(msg, "error");
    } finally {
      setSubmitting(false);
    }
  };

  const openDetailModal = async (complaintId: string) => {
    setDetailLoading(true);
    try {
      const res = await getComplaintDetail(complaintId);
      setDetailData(res);
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Unable to load complaint details.", "error");
    } finally {
      setDetailLoading(false);
    }
  };

  const columns: TableColumn<ComplaintDto>[] = [
    {
      key: "id",
      header: "Complaint",
      render: (c) => (
        <div>
          <p className="font-medium text-[var(--text-heading)]">{c.complaintId}</p>
          <p className="text-xs text-[var(--text-secondary)]">Room {c.roomNumber}</p>
        </div>
      ),
    },
    {
      key: "issue",
      header: "Issue",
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
          {c.safetyHazard && <Badge variant="danger">Hazard</Badge>}
        </div>
      ),
    },
    {
      key: "status",
      header: "Status",
      render: (c) => (
        <div className="space-y-1">
          <Badge variant={statusBadgeVariant(c.status)}>{c.status}</Badge>
          {c.resolutionNotes && c.resolutionNotes !== "None" && (
            <p className="line-clamp-1 text-xs text-[var(--text-secondary)]">
              Note: {c.resolutionNotes}
            </p>
          )}
        </div>
      ),
    },
    {
      key: "deadline",
      header: "Target Deadline",
      render: (c) => (
        <div>
          <Badge variant={deadlineBadgeVariant(c.deadlineState)}>
            {c.deadlineState}
            {c.escalated && c.overdueSeconds > 0
              ? ` (${formatDurationSeconds(c.overdueSeconds)})`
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
      header: "Details",
      className: "text-right",
      render: (c) => (
        <Button
          size="sm"
          variant="secondary"
          disabled={detailLoading}
          onClick={() => void openDetailModal(c.complaintId)}
        >
          View
        </Button>
      ),
    },
  ];

  const issueOptions = category
    ? [
        { value: "", label: "Select a specific issue" },
        ...COMPLAINT_ISSUE_OPTIONS[category].map((iss) => ({ value: iss, label: iss })),
        { value: "__custom__", label: OTHER_ISSUE_LABELS[category] },
      ]
    : [{ value: "", label: "Select a specific issue" }];

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-[var(--border-subtle)] pb-4">
        <div>
          <h2 className="text-xl font-semibold text-[var(--text-heading)]">My Complaints</h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Submit room maintenance complaints and follow assigned urgency and resolution deadlines.
          </p>
        </div>
        <Button variant="secondary" size="sm" onClick={() => void loadData()}>
          Refresh
        </Button>
      </div>

      {errorMsg && <AlertBanner variant="danger" title="Error" message={errorMsg} />}

      {latestSafetyInstructions && (
        <AlertBanner
          variant="danger"
          title="Immediate Safety Instructions"
          message={latestSafetyInstructions}
        />
      )}

      {/* Submit Complaint Section */}
      <section className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5">
        <div className="mb-4">
          <h3 className="text-base font-semibold text-[var(--text-heading)]">
            Submit a New Complaint
          </h3>
          <p className="text-xs text-[var(--text-secondary)]">
            Urgency and resolution target (P1–P4) are assigned automatically based on the issue and safety risk.
          </p>
        </div>

        {!loading && !hasRoom ? (
          <AlertBanner
            variant="warning"
            title="Complaint submission unavailable"
            message="You need an active room allocation before submitting a room complaint. Please contact the Warden or check My Room & Transfers."
          />
        ) : (
          <form onSubmit={(e) => void handleSubmitComplaint(e)} className="space-y-4">
            {hasRoom && (
              <p className="text-xs text-[var(--text-secondary)]">
                Reporting for your allocated room:{" "}
                <span className="font-medium text-[var(--text-heading)]">{roomDisplay}</span>
              </p>
            )}

            {formError && <AlertBanner variant="danger" message={formError} />}

            <div className="grid grid-cols-1 gap-4 sm:grid-cols-2">
              <Select
                label="Category"
                value={category}
                onChange={(e) => handleCategoryChange(e.target.value)}
                options={[
                  { value: "", label: "Select a category" },
                  { value: "Electrical", label: "Electrical" },
                  { value: "Plumbing", label: "Plumbing" },
                  { value: "Furniture", label: "Furniture" },
                  { value: "Cleaning", label: "Cleaning" },
                ]}
              />
              <Select
                label="Specific Issue"
                value={selectedIssue}
                disabled={!category}
                onChange={(e) => {
                  setSelectedIssue(e.target.value);
                  setFormError(null);
                  if (e.target.value !== "__custom__") {
                    setCustomIssue("");
                  }
                }}
                options={issueOptions}
              />
            </div>

            {selectedIssue === "__custom__" && (
              <Input
                label="Describe the Specific Issue"
                required
                value={customIssue}
                onChange={(e) => setCustomIssue(e.target.value)}
                placeholder="e.g., Ceiling fan making loud noise"
                hint="Custom issues receive provisional P3 priority and are flagged for Warden review."
              />
            )}

            <Textarea
              label="Complaint Description"
              required
              value={description}
              onChange={(e) => setDescription(e.target.value)}
              placeholder="Explain where the problem is and what happened..."
            />

            <div className="flex justify-end">
              <Button type="submit" loading={submitting} disabled={!hasRoom}>
                Submit Complaint
              </Button>
            </div>
          </form>
        )}
      </section>

      {/* My Complaints List */}
      <section className="space-y-4">
        <div className="grid grid-cols-1 gap-3 sm:grid-cols-4">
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
              { value: "P1", label: "P1 (Critical)" },
              { value: "P2", label: "P2 (High)" },
              { value: "P3", label: "P3 (Medium)" },
              { value: "P4", label: "P4 (Low)" },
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
          columns={columns}
          data={complaints}
          rowKey={(c) => c.complaintId}
          loading={loading}
          emptyTitle="No complaints found"
          emptyDescription="You haven't filed any complaints matching the active filters."
        />
      </section>

      {/* Complaint Details Modal */}
      <Modal
        open={detailData !== null}
        size="xl"
        title={detailData ? `Complaint ${detailData.complaint.complaintId}` : "Complaint Details"}
        onClose={() => setDetailData(null)}
      >
        {detailData && (
          <ComplaintDetailContent
            complaint={detailData.complaint}
            history={detailData.history}
          />
        )}
      </Modal>
    </div>
  );
}
