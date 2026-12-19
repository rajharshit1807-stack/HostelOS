import { AlertBanner, Badge } from "../ui";
import type { ComplaintDto, ComplaintEventDto } from "../../types/api";
import { formatDateTimeIST, formatDurationSeconds } from "../../utils/format";

export function priorityBadgeVariant(
  priority: string
): "danger" | "warning" | "info" | "neutral" {
  if (priority === "P1") return "danger";
  if (priority === "P2") return "warning";
  if (priority === "P3") return "info";
  return "neutral";
}

export function statusBadgeVariant(status: string): "warning" | "info" | "success" | "neutral" {
  if (status === "Pending") return "warning";
  if (status === "In Progress") return "info";
  if (status === "Resolved") return "success";
  return "neutral";
}

export function deadlineBadgeVariant(
  state: string
): "danger" | "warning" | "success" | "neutral" {
  const lower = state.toLowerCase();
  if (lower.startsWith("escalated")) return "danger";
  if (lower.startsWith("warning")) return "warning";
  if (lower.startsWith("resolved")) {
    return lower.includes("missed") ? "warning" : "success";
  }
  return "neutral";
}

export function ComplaintDetailContent({
  complaint,
  history,
}: {
  complaint: ComplaintDto;
  history: ComplaintEventDto[];
}) {
  return (
    <div className="space-y-4 text-sm">
      {complaint.safetyInstructions && (
        <AlertBanner
          variant="danger"
          title="Safety Instructions"
          message={complaint.safetyInstructions}
        />
      )}

      <div className="flex flex-wrap items-center gap-2">
        <Badge variant={priorityBadgeVariant(complaint.priority)}>{complaint.priority}</Badge>
        <Badge variant={statusBadgeVariant(complaint.status)}>{complaint.status}</Badge>
        <Badge variant={deadlineBadgeVariant(complaint.deadlineState)}>
          {complaint.deadlineState}
          {complaint.escalated && complaint.overdueSeconds > 0
            ? ` (+${formatDurationSeconds(complaint.overdueSeconds)} overdue)`
            : ""}
        </Badge>
        {complaint.safetyHazard && <Badge variant="danger">Safety Hazard</Badge>}
        {complaint.needsWardenReview && <Badge variant="warning">Needs Warden Review</Badge>}
      </div>

      <dl className="divide-y divide-[var(--border-subtle)] rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface-muted)] px-3.5 text-sm">
        <div className="flex justify-between gap-4 py-2">
          <dt className="text-[var(--text-secondary)]">Complaint ID</dt>
          <dd className="font-medium text-[var(--text-heading)]">{complaint.complaintId}</dd>
        </div>
        <div className="flex justify-between gap-4 py-2">
          <dt className="text-[var(--text-secondary)]">Student & Room</dt>
          <dd className="text-[var(--text-primary)]">
            {complaint.studentId} • {complaint.roomNumber}
          </dd>
        </div>
        <div className="flex justify-between gap-4 py-2">
          <dt className="text-[var(--text-secondary)]">Category & Issue</dt>
          <dd className="text-[var(--text-primary)]">
            {complaint.category} — {complaint.issue}
          </dd>
        </div>
        <div className="flex justify-between gap-4 py-2">
          <dt className="text-[var(--text-secondary)]">Submitted</dt>
          <dd className="text-[var(--text-primary)]">{formatDateTimeIST(complaint.createdAt)}</dd>
        </div>
        <div className="flex justify-between gap-4 py-2">
          <dt className="text-[var(--text-secondary)]">Resolution Target</dt>
          <dd className="text-[var(--text-primary)]">{formatDateTimeIST(complaint.deadlineAt)}</dd>
        </div>
        {complaint.startedAt > 0 && (
          <div className="flex justify-between gap-4 py-2">
            <dt className="text-[var(--text-secondary)]">Work Started</dt>
            <dd className="text-[var(--text-primary)]">{formatDateTimeIST(complaint.startedAt)}</dd>
          </div>
        )}
        {complaint.resolvedAt > 0 && (
          <div className="flex justify-between gap-4 py-2">
            <dt className="text-[var(--text-secondary)]">Resolved</dt>
            <dd className="text-[var(--text-primary)]">
              {formatDateTimeIST(complaint.resolvedAt)}
              {complaint.resolutionDurationSeconds > 0
                ? ` (${formatDurationSeconds(complaint.resolutionDurationSeconds)})`
                : ""}
            </dd>
          </div>
        )}
      </dl>

      <div>
        <p className="text-xs font-semibold uppercase tracking-wide text-[var(--text-secondary)]">
          Description
        </p>
        <p className="mt-1 rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] px-3 py-2 text-[var(--text-primary)]">
          {complaint.description}
        </p>
      </div>

      {complaint.resolutionNotes && complaint.resolutionNotes !== "None" && (
        <div>
          <p className="text-xs font-semibold uppercase tracking-wide text-[var(--text-secondary)]">
            Resolution Notes
          </p>
          <p className="mt-1 rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] px-3 py-2 text-[var(--text-primary)]">
            {complaint.resolutionNotes}
          </p>
        </div>
      )}

      {complaint.priorityChangeReason && (
        <div>
          <p className="text-xs font-semibold uppercase tracking-wide text-[var(--text-secondary)]">
            Priority Decision Reason
          </p>
          <p className="mt-1 text-xs text-[var(--text-secondary)]">
            {complaint.priorityChangeReason}
          </p>
        </div>
      )}

      <div>
        <p className="mb-2 text-xs font-semibold uppercase tracking-wide text-[var(--text-secondary)]">
          Complaint History ({history.length})
        </p>
        {history.length === 0 ? (
          <p className="text-xs text-[var(--text-secondary)]">No history events recorded.</p>
        ) : (
          <ul className="space-y-2">
            {history.map((ev) => (
              <li
                key={ev.eventId}
                className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface-muted)] px-3 py-2 text-xs"
              >
                <div className="flex flex-wrap items-center justify-between gap-2">
                  <span className="font-semibold text-[var(--text-heading)]">
                    {ev.eventType}
                    {ev.oldValue || ev.newValue
                      ? ` (${ev.oldValue || "—"} → ${ev.newValue || "—"})`
                      : ""}
                  </span>
                  <span className="text-[var(--text-secondary)]">
                    {formatDateTimeIST(ev.createdAt)} • By {ev.actorId}
                  </span>
                </div>
                {ev.reason && (
                  <p className="mt-1 text-[var(--text-primary)]">{ev.reason}</p>
                )}
              </li>
            ))}
          </ul>
        )}
      </div>
    </div>
  );
}
