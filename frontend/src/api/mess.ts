import { apiDownloadCsv, apiFetch } from "./client";
import type {
  ApiMessageResponse,
  MealCountRecordDto,
  MealDeadlineDto,
  MealDemandSummaryDto,
  MealPreferenceDto,
  MessMenuEntryDto,
} from "../types/api";

export type MealType = "Breakfast" | "Lunch" | "Dinner";

export interface MessMenuResponse {
  ok: boolean;
  timezone: string;
  timezoneOffsetMinutes: number;
  menu: MessMenuEntryDto[];
  deadlines: MealDeadlineDto[];
}

export async function getMessMenu(weekday?: string): Promise<MessMenuResponse> {
  const query = weekday ? `?weekday=${encodeURIComponent(weekday)}` : "";
  return apiFetch<MessMenuResponse>(`/api/mess/menu${query}`);
}

export async function updateMessMenuEntry(payload: {
  weekday: string;
  meal: MealType;
  menuText: string;
  enabled: boolean;
}): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>("/api/mess/menu", {
    method: "PUT",
    body: payload,
  });
}

export async function updateMealDeadline(payload: {
  meal: MealType;
  cutoffTime: string;
  dayOffset: -1 | 0;
  serviceTime: string;
}): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>("/api/mess/deadlines", {
    method: "PUT",
    body: payload,
  });
}

export async function getMyMealPreferences(): Promise<MealPreferenceDto[]> {
  const res = await apiFetch<{ ok: boolean; preferences: MealPreferenceDto[] }>(
    "/api/mess/preferences"
  );
  return res.preferences;
}

export async function setMealPreference(payload: {
  mealDate: string;
  meal: MealType;
  attending: boolean;
}): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>("/api/mess/preferences", {
    method: "PUT",
    body: payload,
  });
}

export async function getMealDemand(
  mealDate: string,
  meal: MealType
): Promise<MealDemandSummaryDto> {
  const params = new URLSearchParams({ date: mealDate, meal });
  const res = await apiFetch<{ ok: boolean; summary: MealDemandSummaryDto }>(
    `/api/mess/demand?${params.toString()}`
  );
  return res.summary;
}

export async function getFinalizedMealCounts(filters?: {
  fromDate?: string;
  toDate?: string;
  meal?: MealType | "";
}): Promise<{ note: string; counts: MealCountRecordDto[] }> {
  const params = new URLSearchParams();
  if (filters?.fromDate) params.set("fromDate", filters.fromDate);
  if (filters?.toDate) params.set("toDate", filters.toDate);
  if (filters?.meal) params.set("meal", filters.meal);
  params.set("format", "json");
  const res = await apiFetch<{
    ok: boolean;
    note: string;
    counts: MealCountRecordDto[];
  }>(`/api/mess/counts?${params.toString()}`);
  return { note: res.note, counts: res.counts };
}

export async function downloadMealCountsCsv(filters?: {
  fromDate?: string;
  toDate?: string;
  meal?: MealType | "";
}): Promise<void> {
  const params = new URLSearchParams();
  if (filters?.fromDate) params.set("fromDate", filters.fromDate);
  if (filters?.toDate) params.set("toDate", filters.toDate);
  if (filters?.meal) params.set("meal", filters.meal);
  params.set("format", "csv");
  await apiDownloadCsv(`/api/mess/counts?${params.toString()}`, "meal_counts_report.csv");
}
