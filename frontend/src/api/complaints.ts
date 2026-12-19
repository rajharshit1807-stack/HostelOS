import { apiFetch } from "./client";
import type { ApiMessageResponse, ComplaintDto, ComplaintEventDto } from "../types/api";

export type ComplaintCategory = "Electrical" | "Plumbing" | "Furniture" | "Cleaning";
export type ComplaintPriority = "P1" | "P2" | "P3" | "P4";
export type ComplaintStatus = "Pending" | "In Progress" | "Resolved";
export type ComplaintDeadlineState = "On Track" | "Warning" | "Escalated" | "Resolved";

// Exact category -> supported predefined hostel issue labels matching backend Complaint.h
export const COMPLAINT_ISSUE_OPTIONS: Record<ComplaintCategory, string[]> = {
  Electrical: [
    "Short circuit",
    "Exposed live wire",
    "Complete room power failure",
    "Faulty tubelight",
  ],
  Plumbing: [
    "Severe flooding",
    "Water supply unavailable",
    "Overflowing toilet",
    "Leaking tap",
  ],
  Furniture: [
    "Broken bed",
    "Unsafe or unstable bed",
    "Collapsed bed",
    "Damaged mattress",
    "Broken study table",
    "Broken chair",
    "Broken room door",
    "Damaged door handle",
    "Faulty door lock",
    "Broken cupboard or wardrobe",
    "Damaged cupboard lock",
    "Broken drawer",
    "Jammed drawer",
    "Loose drawer handle",
    "Damaged shelves",
    "Broken cupboard hinges",
    "Termite infestation in furniture",
  ],
  Cleaning: [
    "Routine room cleaning",
    "Dirty bathroom",
    "Unclean common area",
    "Overflowing dustbin",
    "Garbage not collected",
    "Unpleasant odour",
    "Pest or insect infestation",
  ],
};

export const OTHER_ISSUE_LABELS: Record<ComplaintCategory, string> = {
  Electrical: "Other electrical issue",
  Plumbing: "Other plumbing issue",
  Furniture: "Other furniture issue",
  Cleaning: "Other cleaning issue",
};

export interface SubmitComplaintPayload {
  category: ComplaintCategory;
  issue: string;
  description: string;
}

export async function submitComplaint(
  payload: SubmitComplaintPayload
): Promise<ApiMessageResponse & { complaintId: string; complaint?: ComplaintDto }> {
  return apiFetch<ApiMessageResponse & { complaintId: string; complaint?: ComplaintDto }>(
    "/api/complaints",
    {
      method: "POST",
      body: payload,
    }
  );
}

export async function listComplaints(filters?: {
  category?: string;
  priority?: string;
  status?: string;
  deadlineState?: string;
}): Promise<ComplaintDto[]> {
  const params = new URLSearchParams();
  if (filters?.category) params.set("category", filters.category);
  if (filters?.priority) params.set("priority", filters.priority);
  if (filters?.status) params.set("status", filters.status);
  if (filters?.deadlineState) params.set("deadlineState", filters.deadlineState);
  const query = params.toString();
  const res = await apiFetch<{ ok: boolean; complaints: ComplaintDto[] }>(
    query ? `/api/complaints?${query}` : "/api/complaints"
  );
  return res.complaints;
}

export async function getPrioritizedComplaints(): Promise<{
  pending: ComplaintDto[];
  inProgress: ComplaintDto[];
}> {
  const res = await apiFetch<{
    ok: boolean;
    pending: ComplaintDto[];
    inProgress: ComplaintDto[];
  }>("/api/complaints/prioritized");
  return { pending: res.pending, inProgress: res.inProgress };
}

export async function getComplaintDetail(complaintId: string): Promise<{
  complaint: ComplaintDto;
  history: ComplaintEventDto[];
}> {
  const res = await apiFetch<{
    ok: boolean;
    complaint: ComplaintDto;
    history: ComplaintEventDto[];
  }>(`/api/complaints/${encodeURIComponent(complaintId)}`);
  return { complaint: res.complaint, history: res.history };
}

export async function updateComplaintStatus(
  complaintId: string,
  payload: { status: "In Progress" | "Resolved"; resolutionNotes?: string }
): Promise<ApiMessageResponse> {
  const body: { status: "In Progress" | "Resolved"; resolutionNotes?: string } = {
    status: payload.status,
  };
  if (payload.resolutionNotes && payload.resolutionNotes.trim().length > 0) {
    body.resolutionNotes = payload.resolutionNotes.trim();
  }
  return apiFetch<ApiMessageResponse>(
    `/api/complaints/${encodeURIComponent(complaintId)}/status`,
    {
      method: "PATCH",
      body,
    }
  );
}

export async function overrideComplaintPriority(
  complaintId: string,
  payload: { priority: ComplaintPriority; reason: string }
): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>(
    `/api/complaints/${encodeURIComponent(complaintId)}/priority`,
    {
      method: "PATCH",
      body: payload,
    }
  );
}

export async function undoLastComplaintStatusChange(
  reason: string
): Promise<ApiMessageResponse & { undoneComplaintId: string }> {
  return apiFetch<ApiMessageResponse & { undoneComplaintId: string }>("/api/complaints/undo", {
    method: "POST",
    body: { reason },
  });
}
