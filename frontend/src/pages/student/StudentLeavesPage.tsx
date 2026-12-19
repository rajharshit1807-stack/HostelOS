import { useCallback, useEffect, useState, type FormEvent } from "react";
import { ApiError } from "../../api/client";
import {
  cancelPendingLeave,
  editPendingLeave,
  listLeaves,
  submitLeaveRequest,
} from "../../api/leaves";
import {
  AlertBanner,
  Badge,
  Button,
  ConfirmationDialog,
  DataTable,
  DateInput,
  Modal,
  Textarea,
  type TableColumn,
} from "../../components/ui";
import { useToast } from "../../context/ToastContext";
import type { LeaveRequestDto } from "../../types/api";
import {
  epochSecondsToSplitIstDateTime,
  formatDateTimeIST,
  splitIstDateTimeToEpochSeconds,
  type Meridiem,
  type SplitIstDateTime,
} from "../../utils/format";

const HOUR_OPTIONS = Array.from({ length: 12 }, (_, idx) => {
  const val = String(idx + 1);
  return { value: val, label: val.padStart(2, "0") };
});

const MINUTE_OPTIONS = Array.from({ length: 60 }, (_, idx) => {
  const val = String(idx).padStart(2, "0");
  return { value: val, label: val };
});

const MERIDIEM_OPTIONS: { value: Meridiem; label: string }[] = [
  { value: "AM", label: "AM" },
  { value: "PM", label: "PM" },
];

function createEmptyDeparture(): SplitIstDateTime {
  return { date: "", hour12: "9", minute: "00", meridiem: "AM" };
}

function createEmptyReturn(): SplitIstDateTime {
  return { date: "", hour12: "6", minute: "00", meridiem: "PM" };
}

function DateTimeSplitFields({
  dateLabel,
  timeLabel,
  value,
  onChange,
  idPrefix,
}: {
  dateLabel: string;
  timeLabel: string;
  value: SplitIstDateTime;
  onChange: (next: SplitIstDateTime) => void;
  idPrefix: string;
}) {
  const selectClass =
    "w-full rounded-md border border-[var(--border-default)] bg-[var(--bg-surface)] px-2.5 py-2 text-sm text-[var(--text-primary)] focus:border-[var(--brand-primary)] focus:outline-none focus:ring-2 focus:ring-[var(--brand-tint)]";

  return (
    <div className="grid grid-cols-1 gap-3 sm:grid-cols-2">
      <DateInput
        id={`${idPrefix}-date`}
        label={dateLabel}
        required
        value={value.date}
        onChange={(iso) => onChange({ ...value, date: iso })}
      />
      <div className="space-y-1.5">
        <label
          htmlFor={`${idPrefix}-hour`}
          className="block text-sm font-medium text-[var(--text-primary)]"
        >
          {timeLabel} <span className="text-xs font-normal text-[var(--text-secondary)]">(IST)</span>
        </label>
        <div className="grid grid-cols-3 gap-2">
          <select
            id={`${idPrefix}-hour`}
            aria-label={`${timeLabel} hour`}
            value={value.hour12}
            onChange={(e) => onChange({ ...value, hour12: e.target.value })}
            className={selectClass}
          >
            {HOUR_OPTIONS.map((opt) => (
              <option key={opt.value} value={opt.value}>
                {opt.label}
              </option>
            ))}
          </select>
          <select
            id={`${idPrefix}-minute`}
            aria-label={`${timeLabel} minute`}
            value={value.minute}
            onChange={(e) => onChange({ ...value, minute: e.target.value })}
            className={selectClass}
          >
            {MINUTE_OPTIONS.map((opt) => (
              <option key={opt.value} value={opt.value}>
                {opt.label}
              </option>
            ))}
          </select>
          <select
            id={`${idPrefix}-meridiem`}
            aria-label={`${timeLabel} AM or PM`}
            value={value.meridiem}
            onChange={(e) => onChange({ ...value, meridiem: e.target.value as Meridiem })}
            className={selectClass}
          >
            {MERIDIEM_OPTIONS.map((opt) => (
              <option key={opt.value} value={opt.value}>
                {opt.label}
              </option>
            ))}
          </select>
        </div>
      </div>
    </div>
  );
}

function leaveBadgeVariant(
  status: string
): "warning" | "success" | "danger" | "neutral" {
  if (status === "Pending") return "warning";
  if (status === "Approved") return "success";
  if (status === "Rejected") return "danger";
  return "neutral";
}

export function StudentLeavesPage() {
  const { showToast } = useToast();

  const [leaves, setLeaves] = useState<LeaveRequestDto[]>([]);
  const [loading, setLoading] = useState(true);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);

  // Submit new leave form
  const [departureInput, setDepartureInput] = useState<SplitIstDateTime>(createEmptyDeparture);
  const [returnInput, setReturnInput] = useState<SplitIstDateTime>(createEmptyReturn);
  const [reason, setReason] = useState("");
  const [submitting, setSubmitting] = useState(false);
  const [formError, setFormError] = useState<string | null>(null);

  // Edit pending leave modal
  const [editTarget, setEditTarget] = useState<LeaveRequestDto | null>(null);
  const [editDeparture, setEditDeparture] = useState<SplitIstDateTime>(createEmptyDeparture);
  const [editReturn, setEditReturn] = useState<SplitIstDateTime>(createEmptyReturn);
  const [editReason, setEditReason] = useState("");
  const [editError, setEditError] = useState<string | null>(null);
  const [savingEdit, setSavingEdit] = useState(false);

  // Cancel confirmation dialog
  const [cancelTarget, setCancelTarget] = useState<LeaveRequestDto | null>(null);
  const [cancelling, setCancelling] = useState(false);

  const loadLeaves = useCallback(async () => {
    setLoading(true);
    setErrorMsg(null);
    try {
      const data = await listLeaves();
      setLeaves(data);
    } catch (err) {
      setErrorMsg(err instanceof ApiError ? err.message : "Failed to load leave requests.");
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    void loadLeaves();
  }, [loadLeaves]);

  const handleSubmit = async (e: FormEvent) => {
    e.preventDefault();
    setFormError(null);

    const depEpoch = splitIstDateTimeToEpochSeconds(departureInput);
    const retEpoch = splitIstDateTimeToEpochSeconds(returnInput);
    if (!depEpoch || !retEpoch) {
      setFormError("Please select both departure and expected return dates and times.");
      return;
    }
    if (retEpoch <= depEpoch) {
      setFormError("Expected return date and time must be after departure.");
      return;
    }
    if (!reason.trim()) {
      setFormError("Please provide a reason for your leave application.");
      return;
    }

    setSubmitting(true);
    try {
      const res = await submitLeaveRequest({
        departureAt: depEpoch,
        returnAt: retEpoch,
        reason: reason.trim(),
      });
      showToast(`Leave request ${res.leaveId} submitted.`, "success");
      setDepartureInput(createEmptyDeparture());
      setReturnInput(createEmptyReturn());
      setReason("");
      await loadLeaves();
    } catch (err) {
      const msg = err instanceof ApiError ? err.message : "Could not submit leave request.";
      setFormError(msg);
      showToast(msg, "error");
    } finally {
      setSubmitting(false);
    }
  };

  const openEditModal = (leave: LeaveRequestDto) => {
    setEditTarget(leave);
    setEditDeparture(epochSecondsToSplitIstDateTime(leave.departureAt));
    setEditReturn(epochSecondsToSplitIstDateTime(leave.returnAt));
    setEditReason(leave.reason);
    setEditError(null);
  };

  const handleSaveEdit = async (e: FormEvent) => {
    e.preventDefault();
    if (!editTarget) return;
    setEditError(null);

    const depEpoch = splitIstDateTimeToEpochSeconds(editDeparture);
    const retEpoch = splitIstDateTimeToEpochSeconds(editReturn);
    if (!depEpoch || !retEpoch || retEpoch <= depEpoch) {
      setEditError("Expected return date and time must be after departure.");
      return;
    }
    if (!editReason.trim()) {
      setEditError("Reason cannot be empty.");
      return;
    }

    setSavingEdit(true);
    try {
      const res = await editPendingLeave(editTarget.leaveId, {
        departureAt: depEpoch,
        returnAt: retEpoch,
        reason: editReason.trim(),
      });
      showToast(res.message, "success");
      setEditTarget(null);
      await loadLeaves();
    } catch (err) {
      const msg = err instanceof ApiError ? err.message : "Could not update leave request.";
      setEditError(msg);
      showToast(msg, "error");
    } finally {
      setSavingEdit(false);
    }
  };

  const handleConfirmCancel = async () => {
    if (!cancelTarget) return;
    setCancelling(true);
    try {
      const res = await cancelPendingLeave(cancelTarget.leaveId);
      showToast(res.message, "info");
      setCancelTarget(null);
      await loadLeaves();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not cancel leave request.", "error");
    } finally {
      setCancelling(false);
    }
  };

  const columns: TableColumn<LeaveRequestDto>[] = [
    {
      key: "id",
      header: "Request",
      render: (l) => (
        <div>
          <p className="font-medium text-[var(--text-heading)]">{l.leaveId}</p>
          <p className="text-xs text-[var(--text-secondary)]">
            Submitted {formatDateTimeIST(l.createdAt)}
          </p>
        </div>
      ),
    },
    {
      key: "period",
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
      key: "status",
      header: "Status",
      render: (l) => (
        <div className="space-y-1">
          <Badge variant={leaveBadgeVariant(l.status)}>{l.status}</Badge>
          {l.decisionNote && (
            <p className="text-xs text-[var(--text-secondary)]">Note: {l.decisionNote}</p>
          )}
        </div>
      ),
    },
    {
      key: "actions",
      header: "Actions",
      className: "text-right",
      render: (l) =>
        l.status === "Pending" ? (
          <div className="flex justify-end gap-2">
            <Button size="sm" variant="secondary" onClick={() => openEditModal(l)}>
              Edit
            </Button>
            <Button size="sm" variant="danger" onClick={() => setCancelTarget(l)}>
              Cancel
            </Button>
          </div>
        ) : (
          <span className="text-xs text-[var(--text-secondary)]">Closed</span>
        ),
    },
  ];

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-[var(--border-subtle)] pb-4">
        <div>
          <h2 className="text-xl font-semibold text-[var(--text-heading)]">Leave Requests</h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Submit hostel leave applications, update or cancel pending requests, and track Warden decisions.
          </p>
        </div>
        <Button variant="secondary" size="sm" onClick={() => void loadLeaves()}>
          Refresh
        </Button>
      </div>

      {errorMsg && <AlertBanner variant="danger" title="Error loading leaves" message={errorMsg} />}

      {/* Submit Form */}
      <section className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5">
        <div className="mb-4">
          <h3 className="text-base font-semibold text-[var(--text-heading)]">Apply for Leave</h3>
          <p className="text-xs text-[var(--text-secondary)]">
            All times are recorded in Asia/Kolkata (IST). Approved leave automatically excludes meals whose service time falls within your leave period.
          </p>
        </div>

        <form onSubmit={(e) => void handleSubmit(e)} className="space-y-4">
          {formError && <AlertBanner variant="danger" message={formError} />}
          <div className="space-y-4">
            <DateTimeSplitFields
              idPrefix="leave-departure"
              dateLabel="Departure Date"
              timeLabel="Departure Time"
              value={departureInput}
              onChange={setDepartureInput}
            />
            <DateTimeSplitFields
              idPrefix="leave-return"
              dateLabel="Expected Return Date"
              timeLabel="Expected Return Time"
              value={returnInput}
              onChange={setReturnInput}
            />
          </div>
          <Textarea
            label="Reason for Leave"
            required
            value={reason}
            onChange={(e) => setReason(e.target.value)}
            placeholder="e.g., Going home for family function"
          />
          <div className="flex justify-end">
            <Button type="submit" loading={submitting}>
              Submit Leave Request
            </Button>
          </div>
        </form>
      </section>

      {/* Leave History Table */}
      <section className="space-y-3">
        <h3 className="text-base font-semibold text-[var(--text-heading)]">
          My Leave Applications ({leaves.length})
        </h3>
        <DataTable
          columns={columns}
          data={leaves}
          rowKey={(l) => l.leaveId}
          loading={loading}
          emptyTitle="No leave requests yet"
          emptyDescription="Use the form above to apply for hostel leave."
        />
      </section>

      {/* Edit Pending Leave Modal */}
      <Modal
        open={editTarget !== null}
        title={editTarget ? `Edit Pending Leave — ${editTarget.leaveId}` : "Edit Leave"}
        onClose={() => !savingEdit && setEditTarget(null)}
      >
        {editTarget && (
          <form onSubmit={(e) => void handleSaveEdit(e)} className="space-y-4">
            {editError && <AlertBanner variant="danger" message={editError} />}
            <p className="text-xs text-[var(--text-secondary)]">
              Editing a pending request keeps your original submission time and queue position.
            </p>
            <DateTimeSplitFields
              idPrefix="edit-leave-departure"
              dateLabel="Departure Date"
              timeLabel="Departure Time"
              value={editDeparture}
              onChange={setEditDeparture}
            />
            <DateTimeSplitFields
              idPrefix="edit-leave-return"
              dateLabel="Expected Return Date"
              timeLabel="Expected Return Time"
              value={editReturn}
              onChange={setEditReturn}
            />
            <Textarea
              label="Reason for Leave"
              required
              value={editReason}
              onChange={(e) => setEditReason(e.target.value)}
            />
            <div className="flex justify-end gap-2">
              <Button
                type="button"
                variant="secondary"
                disabled={savingEdit}
                onClick={() => setEditTarget(null)}
              >
                Cancel
              </Button>
              <Button type="submit" loading={savingEdit}>
                Save Changes
              </Button>
            </div>
          </form>
        )}
      </Modal>

      {/* Cancel Confirmation */}
      <ConfirmationDialog
        open={cancelTarget !== null}
        title="Cancel Leave Request?"
        message={
          cancelTarget
            ? `Cancel pending leave request ${cancelTarget.leaveId}? You can submit a new request later if plans change.`
            : ""
        }
        confirmLabel="Cancel Leave"
        danger
        loading={cancelling}
        onConfirm={() => void handleConfirmCancel()}
        onCancel={() => !cancelling && setCancelTarget(null)}
      />
    </div>
  );
}
