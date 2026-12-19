import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import { Download, RefreshCw } from "lucide-react";
import {
  downloadComplaintAnalyticsCsv,
  downloadLeaveAnalyticsCsv,
  downloadMessAnalyticsCsv,
  downloadOverviewCsv,
  downloadRoomAnalyticsCsv,
  getComplaintAnalyticsReport,
  getHostelOverviewReport,
  getLeaveAnalyticsReport,
  getMessAnalyticsReport,
  getRoomAnalyticsReport,
} from "../../api/analytics";
import { ApiError } from "../../api/client";
import { listBlocks, listWardenRooms } from "../../api/rooms";
import { listStudents } from "../../api/users";
import {
  HorizontalBarChart,
  StackedProgressBar,
  StatCard,
  VerticalBarTrendChart,
  type VerticalTrendPoint,
} from "../../components/analytics/SimpleCharts";
import {
  AlertBanner,
  Badge,
  Button,
  DataTable,
  DateInput,
  LoadingIndicator,
  Select,
  type TableColumn,
} from "../../components/ui";
import { useToast } from "../../context/ToastContext";
import type {
  ComplaintAnalyticsDto,
  HostelBlockDto,
  HostelOverviewDto,
  LeaveAnalyticsDto,
  MealAnalyticsRowDto,
  MessAnalyticsDto,
  RoomAnalyticsDto,
  RoomWardenDto,
} from "../../types/api";
import {
  MEAL_TYPES,
  addDaysToDateString,
  computeIstWallTimeToEpoch,
  formatDateDisplayIST,
  formatDateRangeIST,
  formatDateTimeIST,
  getTodayDateIST,
} from "../../utils/format";

type TabKey = "overview" | "occupancy" | "complaints" | "mess" | "leave" | "exports";

const MAX_MESS_RANGE_DAYS = 366;

function inclusiveDayCount(fromYmd: string, toYmd: string): number {
  const [fy, fm, fd] = fromYmd.split("-").map(Number);
  const [ty, tm, td] = toYmd.split("-").map(Number);
  if ([fy, fm, fd, ty, tm, td].some((n) => Number.isNaN(n))) return 0;
  const fromMs = Date.UTC(fy, fm - 1, fd);
  const toMs = Date.UTC(ty, tm - 1, td);
  return Math.floor((toMs - fromMs) / 86_400_000) + 1;
}

function toIstRangeEpochs(fromYmd: string, toYmd: string): {
  fromAt?: number;
  toAt?: number;
  error?: string;
} {
  if (fromYmd && toYmd && fromYmd > toYmd) {
    return { error: "Start date cannot be after end date." };
  }
  const fromAt = fromYmd ? computeIstWallTimeToEpoch(fromYmd, 0, "00:00") : undefined;
  const toAt = toYmd ? computeIstWallTimeToEpoch(toYmd, 0, "23:59") + 59 : undefined;
  return { fromAt, toAt };
}

function validateMessDateRange(fromYmd: string, toYmd: string): string | null {
  if (!fromYmd || !toYmd) {
    return "Select both From date and To date for mess analytics.";
  }
  if (fromYmd > toYmd) {
    return "From date cannot be later than To date.";
  }
  const days = inclusiveDayCount(fromYmd, toYmd);
  if (days < 1 || days > MAX_MESS_RANGE_DAYS) {
    return `Date range cannot exceed ${MAX_MESS_RANGE_DAYS} days (selected ${days} days).`;
  }
  return null;
}

function formatResolutionHours(report: ComplaintAnalyticsDto): string {
  if (!report.hasMeanResolutionMinutes || report.meanResolutionMinutes === null) {
    return "N/A";
  }
  return `${(report.meanResolutionMinutes / 60).toFixed(2)} hrs`;
}

export function WardenAnalyticsPage() {
  const { showToast } = useToast();
  const todayIst = useMemo(() => getTodayDateIST(), []);
  const defaultMessFrom = useMemo(() => addDaysToDateString(todayIst, -6), [todayIst]);

  const [activeTab, setActiveTab] = useState<TabKey>("overview");
  const [loadingInitial, setLoadingInitial] = useState(true);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);

  // Core overview + occupancy state
  const [overview, setOverview] = useState<HostelOverviewDto | null>(null);
  const [totalRegisteredStudents, setTotalRegisteredStudents] = useState<number | null>(null);
  const [roomReport, setRoomReport] = useState<RoomAnalyticsDto | null>(null);
  const [blocks, setBlocks] = useState<HostelBlockDto[]>([]);
  const [rooms, setRooms] = useState<RoomWardenDto[]>([]);

  // Complaint filters & report
  const [cmpFromDate, setCmpFromDate] = useState("");
  const [cmpToDate, setCmpToDate] = useState("");
  const [cmpCategory, setCmpCategory] = useState("");
  const [cmpPriority, setCmpPriority] = useState("");
  const [cmpBlock, setCmpBlock] = useState("");
  const [cmpFilterError, setCmpFilterError] = useState<string | null>(null);
  const [cmpReport, setCmpReport] = useState<ComplaintAnalyticsDto | null>(null);
  const [loadingCmp, setLoadingCmp] = useState(false);

  // Mess filters & report (required <= 366 days)
  const [messFromDate, setMessFromDate] = useState(defaultMessFrom);
  const [messToDate, setMessToDate] = useState(todayIst);
  const [messFilterError, setMessFilterError] = useState<string | null>(null);
  const [messReport, setMessReport] = useState<MessAnalyticsDto | null>(null);
  const [loadingMess, setLoadingMess] = useState(false);

  // Leave filters & report
  const [leaveFromDate, setLeaveFromDate] = useState("");
  const [leaveToDate, setLeaveToDate] = useState("");
  const [leaveFilterError, setLeaveFilterError] = useState<string | null>(null);
  const [leaveReport, setLeaveReport] = useState<LeaveAnalyticsDto | null>(null);
  const [loadingLeave, setLoadingLeave] = useState(false);

  // Export busy indicator
  const [exportingType, setExportingType] = useState<string | null>(null);

  // Request-sequence refs prevent stale out-of-order responses from overwriting newer filter results
  const cmpReqSeqRef = useRef(0);
  const messReqSeqRef = useRef(0);
  const leaveReqSeqRef = useRef(0);

  const fetchComplaints = useCallback(
    async (fDate: string, tDate: string, cat: string, prio: string, blk: string) => {
      if ((fDate && !tDate) || (!fDate && tDate)) {
        setCmpFilterError("Select both From date and To date, or clear both for all dates.");
        return;
      }
      const range = toIstRangeEpochs(fDate, tDate);
      if (range.error) {
        setCmpFilterError(range.error);
        return;
      }
      const seq = ++cmpReqSeqRef.current;
      setCmpFilterError(null);
      setLoadingCmp(true);
      try {
        const res = await getComplaintAnalyticsReport({
          fromAt: range.fromAt,
          toAt: range.toAt,
          category: cat || undefined,
          priority: prio || undefined,
          block: blk || undefined,
        });
        if (seq !== cmpReqSeqRef.current) return;
        setCmpReport(res);
      } catch (err) {
        if (seq !== cmpReqSeqRef.current) return;
        setCmpFilterError(
          err instanceof ApiError ? err.message : "Could not load complaint analytics."
        );
      } finally {
        if (seq === cmpReqSeqRef.current) {
          setLoadingCmp(false);
        }
      }
    },
    []
  );

  const fetchMess = useCallback(async (fDate: string, tDate: string) => {
    const validationErr = validateMessDateRange(fDate, tDate);
    if (validationErr) {
      setMessFilterError(validationErr);
      return;
    }
    const seq = ++messReqSeqRef.current;
    setMessFilterError(null);
    setLoadingMess(true);
    try {
      const res = await getMessAnalyticsReport({ fromDate: fDate, toDate: tDate });
      if (seq !== messReqSeqRef.current) return;
      setMessReport(res);
    } catch (err) {
      if (seq !== messReqSeqRef.current) return;
      setMessFilterError(err instanceof ApiError ? err.message : "Could not load mess analytics.");
    } finally {
      if (seq === messReqSeqRef.current) {
        setLoadingMess(false);
      }
    }
  }, []);

  const fetchLeaves = useCallback(async (fDate: string, tDate: string) => {
    if ((fDate && !tDate) || (!fDate && tDate)) {
      setLeaveFilterError("Select both From date and To date, or clear both for all dates.");
      return;
    }
    const range = toIstRangeEpochs(fDate, tDate);
    if (range.error) {
      setLeaveFilterError(range.error);
      return;
    }
    const seq = ++leaveReqSeqRef.current;
    setLeaveFilterError(null);
    setLoadingLeave(true);
    try {
      const res = await getLeaveAnalyticsReport({
        fromAt: range.fromAt,
        toAt: range.toAt,
      });
      if (seq !== leaveReqSeqRef.current) return;
      setLeaveReport(res);
    } catch (err) {
      if (seq !== leaveReqSeqRef.current) return;
      setLeaveFilterError(
        err instanceof ApiError ? err.message : "Could not load leave analytics."
      );
    } finally {
      if (seq === leaveReqSeqRef.current) {
        setLoadingLeave(false);
      }
    }
  }, []);

  const loadCore = useCallback(async () => {
    setLoadingInitial(true);
    setErrorMsg(null);
    try {
      const [ov, stuAll, rmRep, blkList, rmList] = await Promise.all([
        getHostelOverviewReport(),
        listStudents("all").catch(() => null),
        getRoomAnalyticsReport(),
        listBlocks().catch(() => []),
        listWardenRooms().catch(() => []),
      ]);
      setOverview(ov);
      setTotalRegisteredStudents(stuAll ? stuAll.length : null);
      setRoomReport(rmRep);
      setBlocks(blkList);
      setRooms(rmList);
    } catch (err) {
      setErrorMsg(
        err instanceof ApiError ? err.message : "Failed to load analytics and reports."
      );
    } finally {
      setLoadingInitial(false);
    }
  }, []);

  const handleRefreshAll = () => {
    void loadCore();
    void fetchComplaints(cmpFromDate, cmpToDate, cmpCategory, cmpPriority, cmpBlock);
    void fetchMess(messFromDate, messToDate);
    void fetchLeaves(leaveFromDate, leaveToDate);
  };

  useEffect(() => {
    void loadCore();
  }, [loadCore]);

  // Automatically re-fetch whenever a valid filter combination changes (initial load + updates)
  useEffect(() => {
    void fetchComplaints(cmpFromDate, cmpToDate, cmpCategory, cmpPriority, cmpBlock);
  }, [cmpFromDate, cmpToDate, cmpCategory, cmpPriority, cmpBlock, fetchComplaints]);

  useEffect(() => {
    void fetchMess(messFromDate, messToDate);
  }, [messFromDate, messToDate, fetchMess]);

  useEffect(() => {
    void fetchLeaves(leaveFromDate, leaveToDate);
  }, [leaveFromDate, leaveToDate, fetchLeaves]);

  // Derived block-wise occupancy from authoritative /api/blocks + /api/rooms
  const blockOccupancyRows = useMemo(() => {
    return blocks.map((blk) => {
      const blkRooms = rooms.filter((r) => r.blockId === blk.blockId && r.active);
      const capacity = blkRooms.reduce((acc, r) => acc + r.capacity, 0);
      const occupied = blkRooms.reduce((acc, r) => acc + r.occupiedCount, 0);
      const available = Math.max(0, capacity - occupied);
      const rate = capacity > 0 ? ((occupied / capacity) * 100).toFixed(1) + "%" : "N/A";
      const rateNum = capacity > 0 ? Math.min(100, (occupied / capacity) * 100) : 0;
      return {
        blockId: blk.blockId,
        name: blk.name,
        active: blk.active,
        activeRooms: blkRooms.length,
        capacity,
        occupied,
        available,
        rate,
        rateNum,
      };
    });
  }, [blocks, rooms]);

  // Derived mess aggregates from backend mealRows (no double counting — uses backend totalExcluded)
  const messAggregates = useMemo(() => {
    const rows = messReport?.mealRows ?? [];
    let expectedTotal = 0;
    let eligibleTotal = 0;
    let skippingTotal = 0;
    let leaveTotal = 0;
    let bothTotal = 0;
    let notAttendingTotal = 0;
    let finalizedRows = 0;
    let enabledRows = 0;

    const byMeal: Record<string, number> = { Breakfast: 0, Lunch: 0, Dinner: 0 };
    const byDate = new Map<string, number>();

    for (const r of rows) {
      if (r.finalized) finalizedRows += 1;
      if (r.enabled) {
        enabledRows += 1;
        expectedTotal += r.expectedAttending;
        eligibleTotal += r.eligibleResidents;
        skippingTotal += r.manualOptOuts;
        leaveTotal += r.leaveExclusions;
        bothTotal += r.bothExcluded;
        notAttendingTotal += r.totalExcluded;
        byMeal[r.meal] = (byMeal[r.meal] ?? 0) + r.expectedAttending;
        byDate.set(r.mealDate, (byDate.get(r.mealDate) ?? 0) + r.expectedAttending);
      }
    }

    const sortedDaily = Array.from(byDate.entries()).sort(([a], [b]) => a.localeCompare(b));
    let trendPoints: VerticalTrendPoint[];
    let trendTitle = "Daily Expected Meals Trend";
    if (sortedDaily.length > 31) {
      trendTitle = "Weekly Expected Meals Trend";
      trendPoints = [];
      for (let i = 0; i < sortedDaily.length; i += 7) {
        const chunk = sortedDaily.slice(i, i + 7);
        const startD = chunk[0][0];
        const endD = chunk[chunk.length - 1][0];
        const sum = chunk.reduce((acc, [, v]) => acc + v, 0);
        trendPoints.push({
          label: `W${Math.floor(i / 7) + 1}`,
          value: sum,
          tooltip: `${formatDateRangeIST(startD, endD)}: ${sum} expected meals`,
        });
      }
    } else {
      trendPoints = sortedDaily.map(([ymd, val]) => ({
        label: formatDateDisplayIST(ymd).slice(0, 5), // DD-MM compact tick label
        value: val,
        tooltip: `${formatDateDisplayIST(ymd)}: ${val} expected meals`,
      }));
    }

    const overallRate =
      eligibleTotal > 0 ? ((expectedTotal / eligibleTotal) * 100).toFixed(1) + "%" : "N/A";

    return {
      expectedTotal,
      eligibleTotal,
      skippingTotal,
      leaveTotal,
      bothTotal,
      notAttendingTotal,
      finalizedRows,
      enabledRows,
      overallRate,
      byMeal,
      dailyPoints: trendPoints,
      trendTitle,
    };
  }, [messReport]);

  // Shortcut helpers (state updates automatically trigger validated effect fetches)
  const applyComplaintShortcut = (days: number | "all") => {
    if (days === "all") {
      setCmpFromDate("");
      setCmpToDate("");
    } else {
      setCmpFromDate(addDaysToDateString(todayIst, -(days - 1)));
      setCmpToDate(todayIst);
    }
  };

  const applyMessShortcut = (days: number) => {
    setMessFromDate(addDaysToDateString(todayIst, -(days - 1)));
    setMessToDate(todayIst);
  };

  const applyLeaveShortcut = (days: number | "all") => {
    if (days === "all") {
      setLeaveFromDate("");
      setLeaveToDate("");
    } else {
      setLeaveFromDate(addDaysToDateString(todayIst, -(days - 1)));
      setLeaveToDate(todayIst);
    }
  };

  // CSV Export helper
  const handleExport = async (kind: "overview" | "rooms" | "complaints" | "mess" | "leaves") => {
    setExportingType(kind);
    try {
      if (kind === "overview") {
        await downloadOverviewCsv();
      } else if (kind === "rooms") {
        await downloadRoomAnalyticsCsv();
      } else if (kind === "complaints") {
        if ((cmpFromDate && !cmpToDate) || (!cmpFromDate && cmpToDate)) {
          showToast("Select both From date and To date, or clear both for all dates.", "error");
          return;
        }
        const range = toIstRangeEpochs(cmpFromDate, cmpToDate);
        if (range.error) {
          showToast(range.error, "error");
          return;
        }
        await downloadComplaintAnalyticsCsv({
          fromAt: range.fromAt,
          toAt: range.toAt,
          category: cmpCategory || undefined,
          priority: cmpPriority || undefined,
          block: cmpBlock || undefined,
        });
      } else if (kind === "mess") {
        const err = validateMessDateRange(messFromDate, messToDate);
        if (err) {
          showToast(err, "error");
          return;
        }
        await downloadMessAnalyticsCsv({ fromDate: messFromDate, toDate: messToDate });
      } else {
        if ((leaveFromDate && !leaveToDate) || (!leaveFromDate && leaveToDate)) {
          showToast("Select both From date and To date, or clear both for all dates.", "error");
          return;
        }
        const range = toIstRangeEpochs(leaveFromDate, leaveToDate);
        if (range.error) {
          showToast(range.error, "error");
          return;
        }
        await downloadLeaveAnalyticsCsv({ fromAt: range.fromAt, toAt: range.toAt });
      }
      showToast(`Downloaded ${kind} report CSV.`, "success");
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Failed to download CSV report.", "error");
    } finally {
      setExportingType(null);
    }
  };

  const messRowColumns: TableColumn<MealAnalyticsRowDto>[] = [
    {
      key: "date",
      header: "Date",
      render: (r) => (
        <span className="font-medium text-[var(--text-heading)] whitespace-nowrap">
          {formatDateDisplayIST(r.mealDate)}
        </span>
      ),
    },
    {
      key: "meal",
      header: "Meal",
      render: (r) => <span>{r.meal}</span>,
    },
    {
      key: "status",
      header: "Basis",
      render: (r) => (
        <Badge variant={!r.enabled ? "neutral" : r.finalized ? "success" : "info"}>
          {!r.enabled ? "Unavailable" : r.finalized ? "Finalized" : "Estimate"}
        </Badge>
      ),
    },
    {
      key: "eligible",
      header: "Eligible",
      render: (r) => <span className="tabular-nums">{r.enabled ? r.eligibleResidents : "—"}</span>,
    },
    {
      key: "skipping",
      header: "Skipping",
      render: (r) => <span className="tabular-nums">{r.enabled ? r.manualOptOuts : "—"}</span>,
    },
    {
      key: "leave",
      header: "On Leave",
      render: (r) => <span className="tabular-nums">{r.enabled ? r.leaveExclusions : "—"}</span>,
    },
    {
      key: "both",
      header: "Both",
      render: (r) => <span className="tabular-nums">{r.enabled ? r.bothExcluded : "—"}</span>,
    },
    {
      key: "notAtt",
      header: "Not Attending",
      render: (r) => <span className="tabular-nums font-medium">{r.enabled ? r.totalExcluded : "—"}</span>,
    },
    {
      key: "expected",
      header: "Expected Meals",
      render: (r) => (
        <span className="tabular-nums font-semibold text-[var(--text-heading)]">
          {r.enabled ? r.expectedAttending : "0"}
        </span>
      ),
    },
    {
      key: "rate",
      header: "Participation",
      render: (r) => <span className="tabular-nums text-xs">{r.participationRateDisplay}</span>,
    },
  ];

  const blockColumns: TableColumn<(typeof blockOccupancyRows)[number]>[] = [
    {
      key: "name",
      header: "Hostel Block",
      render: (b) => (
        <div className="flex items-center gap-2">
          <span className="font-medium text-[var(--text-heading)]">{b.name}</span>
          {!b.active && <Badge variant="neutral">Inactive</Badge>}
        </div>
      ),
    },
    {
      key: "rooms",
      header: "Active Rooms",
      render: (b) => <span className="tabular-nums">{b.activeRooms}</span>,
    },
    {
      key: "capacity",
      header: "Capacity",
      render: (b) => <span className="tabular-nums">{b.capacity}</span>,
    },
    {
      key: "occupied",
      header: "Occupied Beds",
      render: (b) => <span className="tabular-nums font-medium">{b.occupied}</span>,
    },
    {
      key: "available",
      header: "Available Beds",
      render: (b) => <span className="tabular-nums">{b.available}</span>,
    },
    {
      key: "occupancy",
      header: "Occupancy",
      render: (b) => (
        <div className="flex items-center gap-2 min-w-[130px]">
          <div className="h-2 flex-1 overflow-hidden rounded-full bg-[var(--bg-surface-muted)]">
            <div
              className="h-full rounded-full bg-[var(--brand-primary)]"
              style={{ width: `${b.rateNum}%` }}
            />
          </div>
          <span className="text-xs font-medium tabular-nums text-[var(--text-heading)] w-12 text-right">
            {b.rate}
          </span>
        </div>
      ),
    },
  ];

  const tabs: { key: TabKey; label: string }[] = [
    { key: "overview", label: "Overview" },
    { key: "occupancy", label: "Hostel Occupancy" },
    { key: "complaints", label: "Complaints" },
    { key: "mess", label: "Mess" },
    { key: "leave", label: "Leave" },
    { key: "exports", label: "Reports & Export" },
  ];

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-[var(--border-subtle)] pb-4">
        <div>
          <h2 className="text-xl font-semibold text-[var(--text-heading)]">
            Analytics &amp; Reports
          </h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Review live hostel occupancy, maintenance performance, expected meal demand, and leave summaries.
          </p>
        </div>
        <Button variant="secondary" size="sm" onClick={handleRefreshAll}>
          <RefreshCw className="h-4 w-4" aria-hidden="true" />
          Refresh
        </Button>
      </div>

      {errorMsg && <AlertBanner variant="danger" title="Error loading analytics" message={errorMsg} />}

      {/* Navigation Tabs */}
      <div className="flex flex-wrap gap-2 border-b border-[var(--border-subtle)] pb-2">
        {tabs.map((tab) => (
          <button
            key={tab.key}
            type="button"
            onClick={() => setActiveTab(tab.key)}
            className={`rounded-lg px-3.5 py-1.5 text-sm font-medium cursor-pointer transition-colors ${
              activeTab === tab.key
                ? "bg-[var(--brand-primary)] text-white"
                : "text-[var(--text-secondary)] hover:bg-[var(--bg-hover)] hover:text-[var(--text-primary)]"
            }`}
          >
            {tab.label}
          </button>
        ))}
      </div>

      {loadingInitial ? (
        <LoadingIndicator label="Loading hostel analytics..." />
      ) : (
        <>
          {/* ================= OVERVIEW TAB ================= */}
          {activeTab === "overview" && overview && (
            <div className="space-y-6">
              <div className="grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-4">
                <StatCard
                  label="Total Registered Students"
                  value={totalRegisteredStudents ?? "N/A"}
                  subtext={`${overview.pendingStudentRegistrations} pending approval`}
                />
                <StatCard
                  label="Approved & Active Students"
                  value={overview.totalApprovedActiveStudents}
                  subtext="Active resident accounts"
                  tone="primary"
                />
                <StatCard
                  label="Allocated Residents"
                  value={overview.occupiedBeds}
                  subtext={`Out of ${overview.totalActiveBedCapacity} active beds`}
                  tone="success"
                />
                <StatCard
                  label="Occupancy Rate"
                  value={overview.occupancyRateDisplay}
                  subtext={`${overview.availableBeds} beds available`}
                />
              </div>

              <div className="grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-4">
                <StatCard
                  label="Total Rooms"
                  value={roomReport?.totalRooms ?? "N/A"}
                  subtext={
                    roomReport ? `${roomReport.activeRooms} active across ${roomReport.activeBlocks} active blocks` : undefined
                  }
                />
                <StatCard
                  label="Open Complaints"
                  value={
                    cmpReport
                      ? cmpReport.pendingComplaints + cmpReport.inProgressComplaints
                      : overview.pendingComplaints
                  }
                  subtext={`${overview.criticalActiveComplaints} critical active • ${overview.escalatedComplaints} overdue`}
                  tone={overview.criticalActiveComplaints > 0 ? "danger" : "default"}
                />
                <StatCard
                  label="Resolved Complaints"
                  value={cmpReport?.resolvedComplaints ?? "N/A"}
                  subtext={
                    cmpReport
                      ? `${cmpReport.totalComplaints} total recorded`
                      : undefined
                  }
                  tone="success"
                />
                <StatCard
                  label="Pending Leave Requests"
                  value={overview.pendingLeaveRequests}
                  subtext={`${overview.studentsCurrentlyOnLeave} currently on approved leave`}
                  tone={overview.pendingLeaveRequests > 0 ? "warning" : "default"}
                />
              </div>

              <div className="grid grid-cols-1 gap-6 lg:grid-cols-2">
                <StackedProgressBar
                  title="Active Bed Capacity"
                  total={overview.totalActiveBedCapacity}
                  segments={[
                    { label: "Occupied Beds", value: overview.occupiedBeds, colorClass: "bg-[var(--brand-primary)]" },
                    { label: "Available Beds", value: overview.availableBeds, colorClass: "bg-[var(--status-success)]" },
                  ]}
                  emptyMessage="No active room capacity configured yet."
                />

                <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5 space-y-3">
                  <div className="flex flex-wrap items-baseline justify-between gap-2">
                    <h4 className="text-sm font-semibold text-[var(--text-heading)]">
                      Today&apos;s Expected Meals ({formatDateDisplayIST(overview.messSummaryDate)})
                    </h4>
                    <Badge variant="info">{overview.messParticipationRateDisplay}</Badge>
                  </div>
                  <div className="grid grid-cols-2 gap-4 text-sm">
                    <div>
                      <p className="text-xs text-[var(--text-secondary)]">Expected Meals Total</p>
                      <p className="mt-0.5 text-xl font-semibold tabular-nums text-[var(--text-heading)]">
                        {overview.messEstimatedMealsTotal}
                      </p>
                    </div>
                    <div>
                      <p className="text-xs text-[var(--text-secondary)]">Eligible Residents</p>
                      <p className="mt-0.5 text-xl font-semibold tabular-nums text-[var(--text-heading)]">
                        {overview.messEligibleResidents}
                      </p>
                    </div>
                  </div>
                  <p className="text-xs text-[var(--text-secondary)]">
                    Expected meal figures are planning estimates, not actual consumption.
                  </p>
                </div>
              </div>

              <p className="text-xs text-[var(--text-secondary)]">
                Snapshot generated at {formatDateTimeIST(overview.generatedAt)} IST. Approved active accounts, allocated residents, and students currently on approved leave are tracked separately.
              </p>
            </div>
          )}

          {/* ================= HOSTEL OCCUPANCY TAB ================= */}
          {activeTab === "occupancy" && roomReport && (
            <div className="space-y-6">
              <div className="grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-4">
                <StatCard
                  label="Total Hostel Blocks"
                  value={roomReport.totalBlocks}
                  subtext={`${roomReport.activeBlocks} active`}
                />
                <StatCard
                  label="Active Rooms"
                  value={roomReport.activeRooms}
                  subtext={`${roomReport.totalRooms} total • ${roomReport.inactiveRooms} inactive`}
                />
                <StatCard
                  label="Bed Capacity"
                  value={roomReport.totalActiveCapacity}
                  subtext={`${roomReport.occupiedBeds} occupied • ${roomReport.availableBeds} available`}
                  tone="primary"
                />
                <StatCard
                  label="Occupancy Rate"
                  value={roomReport.occupancyRateDisplay}
                  subtext="Across active rooms in active blocks"
                  tone="success"
                />
              </div>

              <div className="grid grid-cols-1 gap-6 lg:grid-cols-2">
                <StackedProgressBar
                  title="Bed Occupancy Breakdown"
                  total={roomReport.totalActiveCapacity}
                  segments={[
                    { label: "Occupied", value: roomReport.occupiedBeds, colorClass: "bg-[var(--brand-primary)]" },
                    { label: "Available", value: roomReport.availableBeds, colorClass: "bg-[var(--status-success)]" },
                  ]}
                  emptyMessage="No beds configured yet."
                />
                <HorizontalBarChart
                  title="Room Occupancy Distribution"
                  subtitle="Active rooms grouped by current bed usage (1–6 bed rooms)"
                  items={[
                    { label: "Fully Occupied Rooms", value: roomReport.fullyOccupiedRooms, colorClass: "bg-[var(--brand-primary)]" },
                    { label: "Partially Occupied Rooms", value: roomReport.partiallyOccupiedRooms, colorClass: "bg-[var(--status-warning)]" },
                    { label: "Vacant Rooms", value: roomReport.vacantRooms, colorClass: "bg-[var(--status-success)]" },
                  ]}
                  totalOverride={roomReport.activeRooms}
                  emptyMessage="No active rooms available."
                />
              </div>

              <section className="space-y-3">
                <h3 className="text-sm font-semibold text-[var(--text-heading)]">
                  Block-Wise Occupancy
                </h3>
                <DataTable
                  columns={blockColumns}
                  data={blockOccupancyRows}
                  rowKey={(b) => b.blockId}
                  emptyTitle="No hostel blocks configured"
                  emptyDescription="Create hostel blocks and rooms in Rooms & Transfers to view occupancy."
                />
              </section>
            </div>
          )}

          {/* ================= COMPLAINTS TAB ================= */}
          {activeTab === "complaints" && (
            <div className="space-y-6">
              <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-4 space-y-4">
                <div className="flex flex-wrap items-center gap-2">
                  <span className="text-xs font-medium text-[var(--text-secondary)] mr-1">
                    Quick range:
                  </span>
                  <Button size="sm" variant={!cmpFromDate && !cmpToDate ? "primary" : "secondary"} onClick={() => applyComplaintShortcut("all")}>
                    All time
                  </Button>
                  <Button size="sm" variant="secondary" onClick={() => applyComplaintShortcut(1)}>
                    Today
                  </Button>
                  <Button size="sm" variant="secondary" onClick={() => applyComplaintShortcut(7)}>
                    Last 7 days
                  </Button>
                  <Button size="sm" variant="secondary" onClick={() => applyComplaintShortcut(30)}>
                    Last 30 days
                  </Button>
                </div>

                <div className="grid grid-cols-1 gap-3 sm:grid-cols-2 lg:grid-cols-5 items-end">
                  <DateInput
                    label="From date"
                    value={cmpFromDate}
                    onChange={setCmpFromDate}
                  />
                  <DateInput
                    label="To date"
                    value={cmpToDate}
                    onChange={setCmpToDate}
                  />
                  <Select
                    label="Category"
                    value={cmpCategory}
                    onChange={(e) => setCmpCategory(e.target.value)}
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
                    value={cmpPriority}
                    onChange={(e) => setCmpPriority(e.target.value)}
                    options={[
                      { value: "", label: "All priorities" },
                      { value: "P1", label: "P1 (Critical)" },
                      { value: "P2", label: "P2 (High)" },
                      { value: "P3", label: "P3 (Medium)" },
                      { value: "P4", label: "P4 (Low)" },
                    ]}
                  />
                  <Select
                    label="Block"
                    value={cmpBlock}
                    onChange={(e) => setCmpBlock(e.target.value)}
                    options={[
                      { value: "", label: "All blocks" },
                      ...blocks.map((b) => ({ value: b.name, label: b.name })),
                    ]}
                  />
                </div>

                {cmpFilterError && <AlertBanner variant="danger" message={cmpFilterError} />}
              </div>

              {loadingCmp ? (
                <LoadingIndicator label="Updating complaint analytics..." />
              ) : cmpReport ? (
                <>
                  <div className="grid grid-cols-1 gap-4 sm:grid-cols-3">
                    <StatCard
                      label="Total Complaints"
                      value={cmpReport.totalComplaints}
                      subtext={`${cmpReport.pendingComplaints} pending • ${cmpReport.inProgressComplaints} in progress`}
                    />
                    <StatCard
                      label="Resolution Rate"
                      value={cmpReport.resolutionRateDisplay}
                      subtext={`${cmpReport.resolvedComplaints} resolved`}
                      tone="success"
                    />
                    <StatCard
                      label="Average Resolution Time"
                      value={formatResolutionHours(cmpReport)}
                      subtext={
                        cmpReport.reliableResolvedCount > 0
                          ? `Based on ${cmpReport.reliableResolvedCount} resolved complaint${cmpReport.reliableResolvedCount === 1 ? "" : "s"}`
                          : "No reliable resolved timestamps yet"
                      }
                      tone="primary"
                    />
                  </div>

                  <StackedProgressBar
                    title="Complaint Status Breakdown"
                    total={cmpReport.totalComplaints}
                    segments={[
                      { label: "Pending", value: cmpReport.pendingComplaints, colorClass: "bg-[var(--status-warning)]" },
                      { label: "In Progress", value: cmpReport.inProgressComplaints, colorClass: "bg-[var(--brand-primary)]" },
                      { label: "Resolved", value: cmpReport.resolvedComplaints, colorClass: "bg-[var(--status-success)]" },
                    ]}
                    emptyMessage="No complaints match the selected filters."
                  />

                  <div className="grid grid-cols-1 gap-6 lg:grid-cols-2">
                    <HorizontalBarChart
                      title="Complaints by Category"
                      items={cmpReport.categoryBreakdown.map((c) => ({
                        label: c.category,
                        value: c.count,
                        colorClass: "bg-[var(--brand-primary)]",
                      }))}
                      totalOverride={cmpReport.totalComplaints}
                      emptyMessage="No complaints in the selected range."
                    />
                    <HorizontalBarChart
                      title="Complaints by Priority"
                      items={[
                        { label: "P1 — Critical (1h target)", value: cmpReport.p1Count, colorClass: "bg-[var(--status-danger)]" },
                        { label: "P2 — High (4h target)", value: cmpReport.p2Count, colorClass: "bg-[var(--status-warning)]" },
                        { label: "P3 — Medium (24h target)", value: cmpReport.p3Count, colorClass: "bg-[var(--brand-primary)]" },
                        { label: "P4 — Low (24h target)", value: cmpReport.p4Count, colorClass: "bg-[var(--status-success)]" },
                      ]}
                      totalOverride={cmpReport.totalComplaints}
                      emptyMessage="No complaints in the selected range."
                    />
                  </div>

                  <p className="text-xs text-[var(--text-secondary)]">
                    Showing aggregated complaint statistics for{" "}
                    {cmpFromDate && cmpToDate
                      ? formatDateRangeIST(cmpFromDate, cmpToDate)
                      : cmpFromDate
                        ? `from ${formatDateDisplayIST(cmpFromDate)}`
                        : cmpToDate
                          ? `up to ${formatDateDisplayIST(cmpToDate)}`
                          : "all recorded dates"}
                    . Daily complaint trend series are not provided by the current report summary.
                  </p>
                </>
              ) : null}
            </div>
          )}

          {/* ================= MESS TAB ================= */}
          {activeTab === "mess" && (
            <div className="space-y-6">
              <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-4 space-y-4">
                <div className="flex flex-wrap items-center gap-2">
                  <span className="text-xs font-medium text-[var(--text-secondary)] mr-1">
                    Quick range:
                  </span>
                  <Button size="sm" variant="secondary" onClick={() => applyMessShortcut(1)}>
                    Today
                  </Button>
                  <Button size="sm" variant="secondary" onClick={() => applyMessShortcut(7)}>
                    Last 7 days
                  </Button>
                  <Button size="sm" variant="secondary" onClick={() => applyMessShortcut(30)}>
                    Last 30 days
                  </Button>
                </div>

                <div className="grid grid-cols-1 gap-3 sm:grid-cols-2 items-end">
                  <DateInput
                    label="From date"
                    required
                    value={messFromDate}
                    onChange={setMessFromDate}
                  />
                  <DateInput
                    label="To date"
                    required
                    value={messToDate}
                    onChange={setMessToDate}
                  />
                </div>

                <p className="text-xs text-[var(--text-secondary)]">
                  Maximum supported range: {MAX_MESS_RANGE_DAYS} days. Values represent expected meal demand for planning rather than actual consumption or wastage quantities.
                </p>

                {messFilterError && <AlertBanner variant="danger" message={messFilterError} />}
              </div>

              {loadingMess ? (
                <LoadingIndicator label="Updating mess analytics..." />
              ) : messReport ? (
                <>
                  <div className="grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-4">
                    <StatCard
                      label="Expected Meal Demand"
                      value={messAggregates.expectedTotal}
                      subtext={`${messAggregates.enabledRows} available meal slots`}
                      tone="primary"
                    />
                    <StatCard
                      label="Students Skipping Meals"
                      value={messAggregates.skippingTotal}
                      subtext={`${messAggregates.bothTotal} also on approved leave`}
                      tone="warning"
                    />
                    <StatCard
                      label="Approved Leave Exclusions"
                      value={messAggregates.leaveTotal}
                      subtext={`${messAggregates.notAttendingTotal} total not attending`}
                    />
                    <StatCard
                      label="Finalized Meal Counts"
                      value={messAggregates.finalizedRows}
                      subtext={`Participation rate: ${messAggregates.overallRate}`}
                      tone="success"
                    />
                  </div>

                  <div className="grid grid-cols-1 gap-6 lg:grid-cols-2">
                    <HorizontalBarChart
                      title="Expected Demand by Meal"
                      subtitle={formatDateRangeIST(messReport.fromDate, messReport.toDate)}
                      items={MEAL_TYPES.map((m) => ({
                        label: m,
                        value: messAggregates.byMeal[m] ?? 0,
                        colorClass:
                          m === "Breakfast"
                            ? "bg-[var(--status-warning)]"
                            : m === "Lunch"
                              ? "bg-[var(--brand-primary)]"
                              : "bg-[var(--status-success)]",
                      }))}
                      totalOverride={messAggregates.expectedTotal}
                      emptyMessage="No expected meals in the selected date range."
                    />
                    <VerticalBarTrendChart
                      title={messAggregates.trendTitle}
                      subtitle={formatDateRangeIST(messReport.fromDate, messReport.toDate)}
                      points={messAggregates.dailyPoints}
                      emptyMessage="No meal demand records available for this range."
                    />
                  </div>

                  <section className="space-y-3">
                    <h3 className="text-sm font-semibold text-[var(--text-heading)]">
                      Meal-by-Meal Demand ({formatDateRangeIST(messReport.fromDate, messReport.toDate)})
                    </h3>
                    <DataTable
                      columns={messRowColumns}
                      data={messReport.mealRows}
                      rowKey={(r) => `${r.mealDate}|${r.meal}`}
                      emptyTitle="No meal rows in range"
                      emptyDescription="Choose a valid date range up to 366 days."
                    />
                  </section>
                </>
              ) : null}
            </div>
          )}

          {/* ================= LEAVE TAB ================= */}
          {activeTab === "leave" && (
            <div className="space-y-6">
              <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-4 space-y-4">
                <div className="flex flex-wrap items-center gap-2">
                  <span className="text-xs font-medium text-[var(--text-secondary)] mr-1">
                    Quick range:
                  </span>
                  <Button size="sm" variant={!leaveFromDate && !leaveToDate ? "primary" : "secondary"} onClick={() => applyLeaveShortcut("all")}>
                    All time
                  </Button>
                  <Button size="sm" variant="secondary" onClick={() => applyLeaveShortcut(1)}>
                    Today
                  </Button>
                  <Button size="sm" variant="secondary" onClick={() => applyLeaveShortcut(7)}>
                    Last 7 days
                  </Button>
                  <Button size="sm" variant="secondary" onClick={() => applyLeaveShortcut(30)}>
                    Last 30 days
                  </Button>
                </div>

                <div className="grid grid-cols-1 gap-3 sm:grid-cols-2 items-end">
                  <DateInput
                    label="From date"
                    value={leaveFromDate}
                    onChange={setLeaveFromDate}
                  />
                  <DateInput
                    label="To date"
                    value={leaveToDate}
                    onChange={setLeaveToDate}
                  />
                </div>

                {leaveFilterError && <AlertBanner variant="danger" message={leaveFilterError} />}
              </div>

              {loadingLeave ? (
                <LoadingIndicator label="Updating leave analytics..." />
              ) : leaveReport ? (
                <>
                  <div className="grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-4">
                    <StatCard
                      label="Total Leave Applications"
                      value={leaveReport.totalRequests}
                      subtext={`${leaveReport.pendingRequests} pending review`}
                    />
                    <StatCard
                      label="Approved Applications"
                      value={leaveReport.approvedRequests}
                      subtext={`${leaveReport.rejectedRequests} rejected • ${leaveReport.cancelledRequests} cancelled`}
                      tone="success"
                    />
                    <StatCard
                      label="Currently on Approved Leave"
                      value={leaveReport.currentlyOnApprovedLeave}
                      subtext="Active approved leave window now"
                      tone="primary"
                    />
                    <StatCard
                      label="Upcoming Approved Leave"
                      value={leaveReport.upcomingApprovedLeaves}
                      subtext="Future approved departures"
                      tone="warning"
                    />
                  </div>

                  <HorizontalBarChart
                    title="Leave Applications by Status"
                    subtitle="Pending, rejected, and cancelled requests are not counted as approved absences."
                    items={[
                      { label: "Pending", value: leaveReport.pendingRequests, colorClass: "bg-[var(--status-warning)]" },
                      { label: "Approved", value: leaveReport.approvedRequests, colorClass: "bg-[var(--status-success)]" },
                      { label: "Rejected", value: leaveReport.rejectedRequests, colorClass: "bg-[var(--status-danger)]" },
                      { label: "Cancelled", value: leaveReport.cancelledRequests, colorClass: "bg-[var(--text-secondary)]" },
                    ]}
                    totalOverride={leaveReport.totalRequests}
                    emptyMessage="No leave applications in the selected range."
                  />

                  <p className="text-xs text-[var(--text-secondary)]">
                    Showing aggregated leave counts for{" "}
                    {leaveFromDate && leaveToDate
                      ? formatDateRangeIST(leaveFromDate, leaveToDate)
                      : leaveFromDate
                        ? `from ${formatDateDisplayIST(leaveFromDate)}`
                        : leaveToDate
                          ? `up to ${formatDateDisplayIST(leaveToDate)}`
                          : "all recorded dates"}
                    . Daily leave application trend series are not provided by the current report summary.
                  </p>
                </>
              ) : null}
            </div>
          )}

          {/* ================= REPORTS & EXPORT TAB ================= */}
          {activeTab === "exports" && (
            <div className="space-y-4">
              <p className="text-sm text-[var(--text-secondary)]">
                Download authoritative CSV reports generated directly from the HostelOS backend. Complaint, Mess, and Leave exports use the filters selected in their respective tabs.
              </p>

              <div className="grid grid-cols-1 gap-4 md:grid-cols-2">
                <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5 flex flex-col justify-between gap-4">
                  <div>
                    <h4 className="text-sm font-semibold text-[var(--text-heading)]">
                      Hostel Overview Report
                    </h4>
                    <p className="mt-1 text-xs text-[var(--text-secondary)]">
                      Snapshot of student counts, bed capacity, occupancy, complaints, today&apos;s expected meals, and leave summary.
                    </p>
                  </div>
                  <div>
                    <Button
                      size="sm"
                      loading={exportingType === "overview"}
                      disabled={exportingType !== null}
                      onClick={() => void handleExport("overview")}
                    >
                      <Download className="h-4 w-4" aria-hidden="true" />
                      Download Overview CSV
                    </Button>
                  </div>
                </div>

                <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5 flex flex-col justify-between gap-4">
                  <div>
                    <h4 className="text-sm font-semibold text-[var(--text-heading)]">
                      Hostel Occupancy Report
                    </h4>
                    <p className="mt-1 text-xs text-[var(--text-secondary)]">
                      Block and room counts, bed capacity, occupied/available beds, occupancy rate, and room usage distribution.
                    </p>
                  </div>
                  <div>
                    <Button
                      size="sm"
                      loading={exportingType === "rooms"}
                      disabled={exportingType !== null}
                      onClick={() => void handleExport("rooms")}
                    >
                      <Download className="h-4 w-4" aria-hidden="true" />
                      Download Occupancy CSV
                    </Button>
                  </div>
                </div>

                <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5 flex flex-col justify-between gap-4">
                  <div className="space-y-1">
                    <h4 className="text-sm font-semibold text-[var(--text-heading)]">
                      Complaint Analytics Report
                    </h4>
                    <p className="text-xs text-[var(--text-secondary)]">
                      Status, priority, category, resolution rate, and average resolution time.
                    </p>
                    <p className="text-xs text-[var(--text-secondary)]">
                      Active range:{" "}
                      <span className="font-medium text-[var(--text-primary)]">
                        {cmpFromDate && cmpToDate
                          ? formatDateRangeIST(cmpFromDate, cmpToDate)
                          : "All recorded dates"}
                      </span>
                      {cmpCategory ? ` • ${cmpCategory}` : ""}
                      {cmpPriority ? ` • ${cmpPriority}` : ""}
                      {cmpBlock ? ` • ${cmpBlock}` : ""}
                    </p>
                  </div>
                  <div className="flex flex-wrap gap-2">
                    <Button
                      size="sm"
                      loading={exportingType === "complaints"}
                      disabled={exportingType !== null}
                      onClick={() => void handleExport("complaints")}
                    >
                      <Download className="h-4 w-4" aria-hidden="true" />
                      Download Complaints CSV
                    </Button>
                    <Button size="sm" variant="secondary" onClick={() => setActiveTab("complaints")}>
                      Adjust Filters
                    </Button>
                  </div>
                </div>

                <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5 flex flex-col justify-between gap-4">
                  <div className="space-y-1">
                    <h4 className="text-sm font-semibold text-[var(--text-heading)]">
                      Mess Demand Report
                    </h4>
                    <p className="text-xs text-[var(--text-secondary)]">
                      Meal-by-meal expected demand, opt-outs, approved leave exclusions, and participation rates (max 366 days).
                    </p>
                    <p className="text-xs text-[var(--text-secondary)]">
                      Active range:{" "}
                      <span className="font-medium text-[var(--text-primary)]">
                        {messFromDate && messToDate
                          ? formatDateRangeIST(messFromDate, messToDate)
                          : "Select valid dates"}
                      </span>
                    </p>
                  </div>
                  <div className="flex flex-wrap gap-2">
                    <Button
                      size="sm"
                      loading={exportingType === "mess"}
                      disabled={exportingType !== null}
                      onClick={() => void handleExport("mess")}
                    >
                      <Download className="h-4 w-4" aria-hidden="true" />
                      Download Mess CSV
                    </Button>
                    <Button size="sm" variant="secondary" onClick={() => setActiveTab("mess")}>
                      Adjust Range
                    </Button>
                  </div>
                </div>

                <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5 flex flex-col justify-between gap-4 md:col-span-2">
                  <div className="space-y-1">
                    <h4 className="text-sm font-semibold text-[var(--text-heading)]">
                      Leave Analytics Report
                    </h4>
                    <p className="text-xs text-[var(--text-secondary)]">
                      Total, pending, approved, rejected, cancelled, currently active approved, and upcoming approved leave counts.
                    </p>
                    <p className="text-xs text-[var(--text-secondary)]">
                      Active range:{" "}
                      <span className="font-medium text-[var(--text-primary)]">
                        {leaveFromDate && leaveToDate
                          ? formatDateRangeIST(leaveFromDate, leaveToDate)
                          : "All recorded dates"}
                      </span>
                    </p>
                  </div>
                  <div className="flex flex-wrap gap-2">
                    <Button
                      size="sm"
                      loading={exportingType === "leaves"}
                      disabled={exportingType !== null}
                      onClick={() => void handleExport("leaves")}
                    >
                      <Download className="h-4 w-4" aria-hidden="true" />
                      Download Leave CSV
                    </Button>
                    <Button size="sm" variant="secondary" onClick={() => setActiveTab("leave")}>
                      Adjust Range
                    </Button>
                  </div>
                </div>
              </div>
            </div>
          )}
        </>
      )}
    </div>
  );
}
