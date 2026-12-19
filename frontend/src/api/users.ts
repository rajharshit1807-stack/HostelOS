import { apiFetch } from "./client";
import type { ApiMessageResponse, PublicUserView, StudentProfile } from "../types/api";

export async function listStudents(status: "pending" | "all" = "all"): Promise<StudentProfile[]> {
  const res = await apiFetch<{ ok: boolean; students: StudentProfile[] }>(
    `/api/students?status=${encodeURIComponent(status)}`
  );
  return res.students;
}

export async function reviewStudentApproval(
  studentId: string,
  payload: { approve: boolean; allocateRoomId?: string }
): Promise<ApiMessageResponse & { allocationId: string }> {
  const body: { approve: boolean; allocateRoomId?: string } = {
    approve: payload.approve,
  };
  if (payload.approve && payload.allocateRoomId && payload.allocateRoomId.trim().length > 0) {
    body.allocateRoomId = payload.allocateRoomId.trim();
  }
  return apiFetch<ApiMessageResponse & { allocationId: string }>(
    `/api/students/${encodeURIComponent(studentId)}/approval`,
    {
      method: "PATCH",
      body,
    }
  );
}

export async function listUsers(): Promise<PublicUserView[]> {
  const res = await apiFetch<{ ok: boolean; users: PublicUserView[] }>("/api/users");
  return res.users;
}

export async function setUserActiveStatus(
  userId: string,
  active: boolean
): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>(
    `/api/users/${encodeURIComponent(userId)}/active`,
    {
      method: "PATCH",
      body: { active },
    }
  );
}

export async function createWardenAccount(payload: {
  name: string;
  password: string;
}): Promise<ApiMessageResponse & { wardenId: string }> {
  // Never trim password; backend enforces exact password whitespace preservation
  return apiFetch<ApiMessageResponse & { wardenId: string }>("/api/wardens", {
    method: "POST",
    body: {
      name: payload.name,
      password: payload.password,
    },
  });
}
