import { apiDownloadCsv, apiFetch } from "./client";
import type {
  ComplaintAnalyticsDto,
  HostelOverviewDto,
  LeaveAnalyticsDto,
  MessAnalyticsDto,
  RoomAnalyticsDto,
} from "../types/api";

export interface ComplaintReportFilters {
  fromAt?: number;
  toAt?: number;
  category?: string;
  priority?: string;
  block?: string;
}

export interface MessReportFilters {
  fromDate: string; // YYYY-MM-DD (required, max 366 inclusive days)
  toDate: string;   // YYYY-MM-DD
}

export interface LeaveReportFilters {
  fromAt?: number;
  toAt?: number;
}

function buildComplaintQuery(filters?: ComplaintReportFilters): string {
  const params = new URLSearchParams();
  if (filters?.fromAt && filters.fromAt > 0) params.set("fromAt", String(filters.fromAt));
  if (filters?.toAt && filters.toAt > 0) params.set("toAt", String(filters.toAt));
  if (filters?.category) params.set("category", filters.category);
  if (filters?.priority) params.set("priority", filters.priority);
  if (filters?.block) params.set("block", filters.block);
  return params.toString();
}

function buildLeaveQuery(filters?: LeaveReportFilters): string {
  const params = new URLSearchParams();
  if (filters?.fromAt && filters.fromAt > 0) params.set("fromAt", String(filters.fromAt));
  if (filters?.toAt && filters.toAt > 0) params.set("toAt", String(filters.toAt));
  return params.toString();
}

export async function getHostelOverviewReport(): Promise<HostelOverviewDto> {
  const res = await apiFetch<{ ok: boolean; overview: HostelOverviewDto }>("/api/reports/overview");
  return res.overview;
}

export async function getComplaintAnalyticsReport(
  filters?: ComplaintReportFilters
): Promise<ComplaintAnalyticsDto> {
  const q = buildComplaintQuery(filters);
  const res = await apiFetch<{ ok: boolean; report: ComplaintAnalyticsDto }>(
    q ? `/api/reports/complaints?${q}` : "/api/reports/complaints"
  );
  return res.report;
}

export async function getRoomAnalyticsReport(): Promise<RoomAnalyticsDto> {
  const res = await apiFetch<{ ok: boolean; report: RoomAnalyticsDto }>("/api/reports/rooms");
  return res.report;
}

export async function getMessAnalyticsReport(
  filters: MessReportFilters
): Promise<MessAnalyticsDto> {
  const params = new URLSearchParams({
    fromDate: filters.fromDate,
    toDate: filters.toDate,
  });
  const res = await apiFetch<{ ok: boolean; report: MessAnalyticsDto }>(
    `/api/reports/mess?${params.toString()}`
  );
  return res.report;
}

export async function getLeaveAnalyticsReport(
  filters?: LeaveReportFilters
): Promise<LeaveAnalyticsDto> {
  const q = buildLeaveQuery(filters);
  const res = await apiFetch<{ ok: boolean; report: LeaveAnalyticsDto }>(
    q ? `/api/reports/leaves?${q}` : "/api/reports/leaves"
  );
  return res.report;
}

export async function downloadOverviewCsv(): Promise<void> {
  await apiDownloadCsv("/api/reports/export/overview", "hostel_overview.csv");
}

export async function downloadRoomAnalyticsCsv(): Promise<void> {
  await apiDownloadCsv("/api/reports/export/rooms", "room_analytics.csv");
}

export async function downloadComplaintAnalyticsCsv(
  filters?: ComplaintReportFilters
): Promise<void> {
  const q = buildComplaintQuery(filters);
  await apiDownloadCsv(
    q ? `/api/reports/export/complaints?${q}` : "/api/reports/export/complaints",
    "complaint_analytics.csv"
  );
}

export async function downloadMessAnalyticsCsv(filters: MessReportFilters): Promise<void> {
  const params = new URLSearchParams({
    fromDate: filters.fromDate,
    toDate: filters.toDate,
  });
  await apiDownloadCsv(
    `/api/reports/export/mess?${params.toString()}`,
    `mess_analytics_${filters.fromDate}_to_${filters.toDate}.csv`
  );
}

export async function downloadLeaveAnalyticsCsv(
  filters?: LeaveReportFilters
): Promise<void> {
  const q = buildLeaveQuery(filters);
  await apiDownloadCsv(
    q ? `/api/reports/export/leaves?${q}` : "/api/reports/export/leaves",
    "leave_analytics.csv"
  );
}
