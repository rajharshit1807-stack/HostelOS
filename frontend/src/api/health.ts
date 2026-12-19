import type { HealthResponse } from "../types/api";
import { apiFetch } from "./client";

export async function fetchApiHealth(): Promise<HealthResponse> {
  return apiFetch<HealthResponse>("/api/health", {
    method: "GET",
    skipAuthRedirect: true,
    skipCsrf: true,
  });
}
