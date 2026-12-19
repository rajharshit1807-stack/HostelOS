import { apiFetch } from "./client";
import type { ApiMessageResponse, LeaveRequestDto } from "../types/api";

export type LeaveScope = "pending" | "active" | "all";
export type LeaveStatus = "Pending" | "Approved" | "Rejected" | "Cancelled";

export async function listLeaves(filters?: {
  scope?: LeaveScope;
  status?: LeaveStatus | "";
  fromAt?: number;
  toAt?: number;
}): Promise<LeaveRequestDto[]> {
  const params = new URLSearchParams();
  if (filters?.scope) params.set("scope", filters.scope);
  if (filters?.status) params.set("status", filters.status);
  if (filters?.fromAt && filters.fromAt > 0) params.set("fromAt", String(filters.fromAt));
  if (filters?.toAt && filters.toAt > 0) params.set("toAt", String(filters.toAt));
  const query = params.toString();
  const res = await apiFetch<{ ok: boolean; leaves: LeaveRequestDto[] }>(
    query ? `/api/leaves?${query}` : "/api/leaves"
  );
  return res.leaves;
}

export async function submitLeaveRequest(payload: {
  departureAt: number;
  returnAt: number;
  reason: string;
}): Promise<ApiMessageResponse & { leaveId: string }> {
  return apiFetch<ApiMessageResponse & { leaveId: string }>("/api/leaves", {
    method: "POST",
    body: payload,
  });
}

export async function editPendingLeave(
  leaveId: string,
  payload: {
    departureAt: number;
    returnAt: number;
    reason: string;
  }
): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>(`/api/leaves/${encodeURIComponent(leaveId)}`, {
    method: "PATCH",
    body: payload,
  });
}

export async function cancelPendingLeave(leaveId: string): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>(`/api/leaves/${encodeURIComponent(leaveId)}`, {
    method: "DELETE",
  });
}

export async function decideLeaveRequest(
  leaveId: string,
  payload: { approve: boolean; note?: string }
): Promise<ApiMessageResponse> {
  const body: { approve: boolean; note?: string } = { approve: payload.approve };
  if (payload.note && payload.note.trim().length > 0) {
    body.note = payload.note.trim();
  }
  return apiFetch<ApiMessageResponse>(
    `/api/leaves/${encodeURIComponent(leaveId)}/decision`,
    {
      method: "PATCH",
      body,
    }
  );
}
