import type {
  ApiMessageResponse,
  LoginResponse,
  MeResponse,
  RegisterStudentPayload,
  RegisterStudentResponse,
} from "../types/api";
import { apiFetch, setMemoryCsrfToken } from "./client";

export async function loginRequest(
  identifier: string,
  password: string
): Promise<LoginResponse> {
  const data = await apiFetch<LoginResponse>("/api/auth/login", {
    method: "POST",
    body: {
      identifier: identifier.trim(),
      password, // Preserve exact entered password including leading/trailing spaces
    },
    skipAuthRedirect: true,
    skipCsrf: true,
  });
  setMemoryCsrfToken(data.csrfToken);
  return data;
}

export async function registerStudentRequest(
  payload: RegisterStudentPayload
): Promise<RegisterStudentResponse> {
  const trimmedRoom = payload.preferredRoomId ? payload.preferredRoomId.trim() : "";
  return apiFetch<RegisterStudentResponse>("/api/auth/register", {
    method: "POST",
    body: {
      name: payload.name.trim(),
      rollNumber: payload.rollNumber.trim(),
      password: payload.password, // Preserve exact entered password including spaces
      ...(trimmedRoom ? { preferredRoomId: trimmedRoom } : {}),
    },
    skipAuthRedirect: true,
    skipCsrf: true,
  });
}

export async function logoutRequest(): Promise<ApiMessageResponse> {
  try {
    return await apiFetch<ApiMessageResponse>("/api/auth/logout", {
      method: "POST",
      body: {},
      skipAuthRedirect: true,
    });
  } finally {
    setMemoryCsrfToken("");
  }
}

export async function fetchCurrentUser(): Promise<MeResponse> {
  return apiFetch<MeResponse>("/api/me", {
    method: "GET",
    skipAuthRedirect: true,
  });
}

export async function updateOwnNameRequest(name: string): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>("/api/me", {
    method: "PATCH",
    body: { name: name.trim() },
  });
}

export async function changePasswordRequest(
  currentPassword: string,
  newPassword: string
): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>("/api/me/password", {
    method: "POST",
    body: {
      currentPassword, // Preserve exact entered passwords literally
      newPassword,
    },
    skipAuthRedirect: true,
  });
}
