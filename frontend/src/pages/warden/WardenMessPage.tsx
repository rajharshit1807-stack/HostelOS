import { useCallback, useEffect, useMemo, useRef, useState, type FormEvent } from "react";
import { Download } from "lucide-react";
import { ApiError } from "../../api/client";
import {
  downloadMealCountsCsv,
  getFinalizedMealCounts,
  getMealDemand,
  getMessMenu,
  updateMealDeadline,
  updateMessMenuEntry,
  type MealType,
} from "../../api/mess";
import {
  AlertBanner,
  Badge,
  Button,
  DataTable,
  DateInput,
  Input,
  LoadingIndicator,
  Modal,
  Select,
  Textarea,
  type TableColumn,
} from "../../components/ui";
import { useToast } from "../../context/ToastContext";
import type {
  MealCountRecordDto,
  MealDeadlineDto,
  MealDemandSummaryDto,
  MessMenuEntryDto,
} from "../../types/api";
import {
  MEAL_TYPES,
  WEEKDAYS,
  formatDateDisplayIST,
  formatDateTimeIST,
  formatDeadlineLabel,
  formatTime12h,
  getTodayDateIST,
} from "../../utils/format";

type TabKey = "demand" | "menu" | "deadlines" | "history";

export function WardenMessPage() {
  const { showToast } = useToast();

  const todayIst = useMemo(() => getTodayDateIST(), []);
  const [activeTab, setActiveTab] = useState<TabKey>("demand");
  const [demandDate, setDemandDate] = useState(todayIst);

  const [loading, setLoading] = useState(true);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);

  const [menu, setMenu] = useState<MessMenuEntryDto[]>([]);
  const [deadlines, setDeadlines] = useState<MealDeadlineDto[]>([]);
  const [demands, setDemands] = useState<MealDemandSummaryDto[]>([]);

  // Finalized counts history filters
  const [countFromDate, setCountFromDate] = useState("");
  const [countToDate, setCountToDate] = useState("");
  const [countMealFilter, setCountMealFilter] = useState<MealType | "">("");
  const [countsNote, setCountsNote] = useState("");
  const [counts, setCounts] = useState<MealCountRecordDto[]>([]);
  const [exportingCsv, setExportingCsv] = useState(false);

  // Edit weekly menu modal
  const [editSlot, setEditSlot] = useState<MessMenuEntryDto | null>(null);
  const [editMenuText, setEditMenuText] = useState("");
  const [editMenuEnabled, setEditMenuEnabled] = useState(true);
  const [savingMenu, setSavingMenu] = useState(false);

  // Deadline edit state per meal
  const [deadlineDrafts, setDeadlineDrafts] = useState<
    Record<MealType, { cutoffTime: string; dayOffset: -1 | 0; serviceTime: string }>
  >({
    Breakfast: { cutoffTime: "22:00", dayOffset: -1, serviceTime: "07:30" },
    Lunch: { cutoffTime: "09:00", dayOffset: 0, serviceTime: "12:30" },
    Dinner: { cutoffTime: "16:00", dayOffset: 0, serviceTime: "19:30" },
  });
  const [savingMealDeadline, setSavingMealDeadline] = useState<MealType | null>(null);
  const dirtyDeadlineMealsRef = useRef<Set<MealType>>(new Set());

  const loadDemand = useCallback(async (dateStr: string) => {
    const results = await Promise.all(MEAL_TYPES.map((m) => getMealDemand(dateStr, m)));
    setDemands(results);
  }, []);

  const loadCounts = useCallback(async () => {
    const res = await getFinalizedMealCounts({
      fromDate: countFromDate || undefined,
      toDate: countToDate || undefined,
      meal: countMealFilter || undefined,
    });
    setCountsNote(res.note);
    setCounts(res.counts);
  }, [countFromDate, countToDate, countMealFilter]);

  const loadAll = useCallback(async () => {
    setLoading(true);
    setErrorMsg(null);
    try {
      const [menuRes] = await Promise.all([
        getMessMenu(),
        loadDemand(demandDate),
        loadCounts(),
      ]);
      setMenu(menuRes.menu);
      setDeadlines(menuRes.deadlines);
      setDeadlineDrafts((prev) => {
        const next = { ...prev };
        for (const dl of menuRes.deadlines) {
          if (!dirtyDeadlineMealsRef.current.has(dl.meal)) {
            next[dl.meal] = {
              cutoffTime: dl.cutoffTime,
              dayOffset: dl.dayOffset === -1 ? -1 : 0,
              serviceTime: dl.serviceTime,
            };
          }
        }
        return next;
      });
    } catch (err) {
      setErrorMsg(err instanceof ApiError ? err.message : "Failed to load mess operations data.");
    } finally {
      setLoading(false);
    }
  }, [demandDate, loadDemand, loadCounts]);

  useEffect(() => {
    void loadAll();
  }, [loadAll]);

  const menuLookup = useMemo(() => {
    const map = new Map<string, MessMenuEntryDto>();
    for (const entry of menu) {
      map.set(`${entry.weekday}|${entry.meal}`, entry);
    }
    return map;
  }, [menu]);

  const openEditSlot = (entry: MessMenuEntryDto) => {
    setEditSlot(entry);
    setEditMenuText(entry.menuText);
    setEditMenuEnabled(entry.enabled);
  };

  const handleSaveMenuSlot = async (e: FormEvent) => {
    e.preventDefault();
    if (!editSlot) return;
    if (!editMenuText.trim()) {
      showToast("Menu text cannot be empty.", "error");
      return;
    }
    setSavingMenu(true);
    try {
      const res = await updateMessMenuEntry({
        weekday: editSlot.weekday,
        meal: editSlot.meal,
        menuText: editMenuText.trim(),
        enabled: editMenuEnabled,
      });
      showToast(res.message, "success");
      setEditSlot(null);
      await loadAll();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not update menu slot.", "error");
    } finally {
      setSavingMenu(false);
    }
  };

  const handleSaveDeadline = async (meal: MealType) => {
    const draft = deadlineDrafts[meal];
    setSavingMealDeadline(meal);
    try {
      const res = await updateMealDeadline({
        meal,
        cutoffTime: draft.cutoffTime,
        dayOffset: draft.dayOffset,
        serviceTime: draft.serviceTime,
      });
      dirtyDeadlineMealsRef.current.delete(meal);
      showToast(res.message, "success");
      await loadAll();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not update meal deadline.", "error");
    } finally {
      setSavingMealDeadline(null);
    }
  };

  const handleExportCsv = async () => {
    setExportingCsv(true);
    try {
      await downloadMealCountsCsv({
        fromDate: countFromDate || undefined,
        toDate: countToDate || undefined,
        meal: countMealFilter || undefined,
      });
      showToast("Meal count CSV downloaded.", "success");
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Failed to export meal counts CSV.", "error");
    } finally {
      setExportingCsv(false);
    }
  };

  const countColumns: TableColumn<MealCountRecordDto>[] = [
    {
      key: "date",
      header: "Meal Date",
      render: (r) => <span className="font-medium text-[var(--text-heading)]">{formatDateDisplayIST(r.mealDate)}</span>,
    },
    {
      key: "meal",
      header: "Meal",
      render: (r) => <span>{r.meal}</span>,
    },
    {
      key: "count",
      header: "Final Planned Demand",
      render: (r) => <span className="font-semibold text-[var(--text-heading)]">{r.finalCount}</span>,
    },
    {
      key: "basis",
      header: "Basis",
      render: (r) => <span className="text-xs text-[var(--text-secondary)]">{r.demandBasis}</span>,
    },
    {
      key: "cutoff",
      header: "Cutoff (IST)",
      render: (r) => <span className="text-xs text-[var(--text-secondary)]">{formatDateTimeIST(r.cutoffAt)}</span>,
    },
    {
      key: "finalised",
      header: "Finalized At (IST)",
      render: (r) => <span className="text-xs text-[var(--text-secondary)]">{formatDateTimeIST(r.finalisedAt)}</span>,
    },
  ];

  const totalExpectedForDay = useMemo(
    () => demands.reduce((acc, d) => acc + (d.enabled ? d.expectedCount : 0), 0),
    [demands]
  );

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-[var(--border-subtle)] pb-4">
        <div>
          <h2 className="text-xl font-semibold text-[var(--text-heading)]">Mess Operations</h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Estimate expected meals to help reduce food wastage, update weekly menus, and manage opt-out deadlines.
          </p>
        </div>
        <Button variant="secondary" size="sm" onClick={() => void loadAll()}>
          Refresh
        </Button>
      </div>

      {errorMsg && <AlertBanner variant="danger" title="Error" message={errorMsg} />}

      {/* Navigation Tabs */}
      <div className="flex flex-wrap gap-2 border-b border-[var(--border-subtle)] pb-2">
        {(
          [
            { key: "demand", label: "Daily Meal Demand" },
            { key: "menu", label: "Weekly Menu" },
            { key: "deadlines", label: "Meal Deadlines" },
            { key: "history", label: `Finalized Counts (${counts.length})` },
          ] as { key: TabKey; label: string }[]
        ).map((tab) => (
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

      {loading ? (
        <LoadingIndicator label="Loading mess operations..." />
      ) : (
        <>
          {activeTab === "demand" && (
            <div className="space-y-4">
              <div className="flex flex-wrap items-end justify-between gap-3">
                <div>
                  <h3 className="text-base font-semibold text-[var(--text-heading)]">
                    Expected Meals — {formatDateDisplayIST(demandDate)}
                  </h3>
                  <p className="text-xs text-[var(--text-secondary)]">
                    Total expected meals for available menus: <span className="font-semibold text-[var(--text-heading)]">{totalExpectedForDay}</span>.
                  </p>
                </div>
                <DateInput
                  label="Select date"
                  value={demandDate}
                  onChange={(iso) => {
                    if (iso) setDemandDate(iso);
                  }}
                  className="w-44"
                />
              </div>

              <div className="grid grid-cols-1 gap-4 lg:grid-cols-3">
                {demands.map((d) => (
                  <div
                    key={d.meal}
                    className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-4 space-y-3"
                  >
                    <div className="flex items-start justify-between gap-2">
                      <div>
                        <h4 className="text-base font-semibold text-[var(--text-heading)]">{d.meal}</h4>
                        <p className="text-xs text-[var(--text-secondary)]">
                          Service: {formatDateTimeIST(d.serviceAt)}
                        </p>
                      </div>
                      <Badge
                        variant={!d.enabled ? "neutral" : d.finalized ? "success" : "info"}
                      >
                        {!d.enabled ? "Disabled" : d.finalized ? "Finalized" : "Live Estimate"}
                      </Badge>
                    </div>

                    <dl className="divide-y divide-[var(--border-subtle)] text-sm">
                      <div className="flex justify-between py-2">
                        <dt className="text-[var(--text-secondary)]">Expected Meals</dt>
                        <dd className="font-semibold text-[var(--text-heading)]">
                          {d.enabled ? d.expectedCount : "0 (Unavailable)"}
                        </dd>
                      </div>
                      <div className="flex justify-between py-2">
                        <dt className="text-[var(--text-secondary)]">Total Eligible Students</dt>
                        <dd className="text-[var(--text-primary)]">{d.eligibleResidents}</dd>
                      </div>
                      <div className="flex justify-between py-2">
                        <dt className="text-[var(--text-secondary)]">Students Skipping Meals</dt>
                        <dd className="text-[var(--text-primary)]">{d.manualOptOuts}</dd>
                      </div>
                      <div className="flex justify-between py-2">
                        <dt className="text-[var(--text-secondary)]">Students on Leave</dt>
                        <dd className="text-[var(--text-primary)]">{d.leaveExclusions}</dd>
                      </div>
                      <div className="flex justify-between py-2">
                        <dt className="text-[var(--text-secondary)]">Skipping and on Leave</dt>
                        <dd className="text-[var(--text-primary)]">{d.bothExcluded}</dd>
                      </div>
                      <div className="flex justify-between py-2">
                        <dt className="text-[var(--text-secondary)]">Total Students Not Attending</dt>
                        <dd className="font-medium text-[var(--text-heading)]">{d.totalExcluded}</dd>
                      </div>
                    </dl>

                    <p className="text-xs text-[var(--text-secondary)]">
                      Cutoff: {formatDateTimeIST(d.cutoffAt)}
                    </p>
                  </div>
                ))}
              </div>

              <p className="text-xs text-[var(--text-secondary)]">
                Meal counts are estimates for planning purposes rather than actual consumption.
              </p>
            </div>
          )}

          {activeTab === "menu" && (
            <div className="overflow-x-auto rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)]">
              <table className="w-full border-collapse text-left text-sm">
                <thead>
                  <tr className="border-b border-[var(--border-subtle)] bg-[var(--bg-surface-muted)]">
                    <th className="px-4 py-2.5 text-xs font-semibold uppercase tracking-wide text-[var(--text-secondary)]">
                      Day
                    </th>
                    {MEAL_TYPES.map((meal) => (
                      <th
                        key={meal}
                        className="px-4 py-2.5 text-xs font-semibold uppercase tracking-wide text-[var(--text-secondary)]"
                      >
                        {meal}
                      </th>
                    ))}
                  </tr>
                </thead>
                <tbody className="divide-y divide-[var(--border-subtle)]">
                  {WEEKDAYS.map((day) => (
                    <tr key={day} className="hover:bg-[var(--bg-hover)]/40">
                      <td className="px-4 py-3 font-medium text-[var(--text-heading)] whitespace-nowrap">
                        {day}
                      </td>
                      {MEAL_TYPES.map((meal) => {
                        const entry = menuLookup.get(`${day}|${meal}`);
                        return (
                          <td key={meal} className="px-4 py-3 align-top">
                            {entry ? (
                              <div className="flex flex-col gap-1.5">
                                <div className="flex items-start justify-between gap-2">
                                  <span
                                    className={`text-sm ${
                                      entry.enabled
                                        ? "text-[var(--text-primary)]"
                                        : "italic text-[var(--text-secondary)]"
                                    }`}
                                  >
                                    {entry.menuText}
                                  </span>
                                  <Badge variant={entry.enabled ? "success" : "neutral"}>
                                    {entry.enabled ? "On" : "Off"}
                                  </Badge>
                                </div>
                                <div>
                                  <Button
                                    size="sm"
                                    variant="secondary"
                                    onClick={() => openEditSlot(entry)}
                                  >
                                    Edit
                                  </Button>
                                </div>
                              </div>
                            ) : (
                              <span className="text-xs text-[var(--text-secondary)]">—</span>
                            )}
                          </td>
                        );
                      })}
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          )}

          {activeTab === "deadlines" && (
            <div className="space-y-4">
              <p className="text-sm text-[var(--text-secondary)]">
                Configure opt-out deadlines and meal service timings in Asia/Kolkata (IST). Cutoff must strictly precede service time.
              </p>
              <div className="grid grid-cols-1 gap-4 md:grid-cols-3">
                {MEAL_TYPES.map((meal) => {
                  const saved = deadlines.find((d) => d.meal === meal);
                  const draft = deadlineDrafts[meal];
                  return (
                    <div
                      key={meal}
                      className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-4 space-y-4"
                    >
                      <div>
                        <h4 className="text-base font-semibold text-[var(--text-heading)]">{meal}</h4>
                        {saved && (
                          <p className="text-xs text-[var(--text-secondary)]">
                            Current: {formatDeadlineLabel(saved.dayOffset, saved.cutoffTime)} • Service {formatTime12h(saved.serviceTime)}
                          </p>
                        )}
                      </div>

                      <Select
                        label="Cutoff Day"
                        value={String(draft.dayOffset)}
                        onChange={(e) => {
                          dirtyDeadlineMealsRef.current.add(meal);
                          setDeadlineDrafts((prev) => ({
                            ...prev,
                            [meal]: {
                              ...prev[meal],
                              dayOffset: e.target.value === "-1" ? -1 : 0,
                            },
                          }));
                        }}
                        options={[
                          { value: "-1", label: "Previous day" },
                          { value: "0", label: "Same day" },
                        ]}
                      />

                      <Input
                        label="Cutoff Time (IST)"
                        type="time"
                        value={draft.cutoffTime}
                        onChange={(e) => {
                          dirtyDeadlineMealsRef.current.add(meal);
                          setDeadlineDrafts((prev) => ({
                            ...prev,
                            [meal]: { ...prev[meal], cutoffTime: e.target.value },
                          }));
                        }}
                      />

                      <Input
                        label="Service Time (IST)"
                        type="time"
                        value={draft.serviceTime}
                        onChange={(e) => {
                          dirtyDeadlineMealsRef.current.add(meal);
                          setDeadlineDrafts((prev) => ({
                            ...prev,
                            [meal]: { ...prev[meal], serviceTime: e.target.value },
                          }));
                        }}
                      />

                      <Button
                        size="sm"
                        loading={savingMealDeadline === meal}
                        disabled={savingMealDeadline !== null}
                        onClick={() => void handleSaveDeadline(meal)}
                      >
                        Save {meal} Schedule
                      </Button>
                    </div>
                  );
                })}
              </div>
            </div>
          )}

          {activeTab === "history" && (
            <div className="space-y-4">
              <div className="flex flex-wrap items-end justify-between gap-3">
                <div className="grid grid-cols-1 gap-3 sm:grid-cols-3">
                  <DateInput
                    label="From date"
                    value={countFromDate}
                    onChange={(iso) => setCountFromDate(iso)}
                  />
                  <DateInput
                    label="To date"
                    value={countToDate}
                    onChange={(iso) => setCountToDate(iso)}
                  />
                  <Select
                    label="Meal"
                    value={countMealFilter}
                    onChange={(e) => setCountMealFilter(e.target.value as MealType | "")}
                    options={[
                      { value: "", label: "All meals" },
                      { value: "Breakfast", label: "Breakfast" },
                      { value: "Lunch", label: "Lunch" },
                      { value: "Dinner", label: "Dinner" },
                    ]}
                  />
                </div>
                <Button
                  size="sm"
                  variant="secondary"
                  loading={exportingCsv}
                  onClick={() => void handleExportCsv()}
                >
                  <Download className="h-4 w-4" aria-hidden="true" />
                  Export CSV
                </Button>
              </div>

              {countsNote && (
                <p className="text-xs text-[var(--text-secondary)]">{countsNote}</p>
              )}

              <DataTable
                columns={countColumns}
                data={counts}
                rowKey={(r) => `${r.mealDate}|${r.meal}`}
                emptyTitle="No finalized meal counts yet"
                emptyDescription="Meal demand snapshots are recorded automatically once a meal's cutoff time passes."
              />
            </div>
          )}
        </>
      )}

      {/* Edit Menu Slot Modal */}
      <Modal
        open={editSlot !== null}
        title={editSlot ? `Edit Menu — ${editSlot.weekday} ${editSlot.meal}` : "Edit Menu"}
        onClose={() => !savingMenu && setEditSlot(null)}
      >
        {editSlot && (
          <form onSubmit={(e) => void handleSaveMenuSlot(e)} className="space-y-4">
            <Textarea
              label="Menu Description"
              required
              value={editMenuText}
              onChange={(e) => setEditMenuText(e.target.value)}
              placeholder="e.g., Idli, Sambar, Coconut Chutney & Tea"
            />
            <label className="inline-flex items-center gap-2 text-sm text-[var(--text-primary)] cursor-pointer">
              <input
                type="checkbox"
                checked={editMenuEnabled}
                onChange={(e) => setEditMenuEnabled(e.target.checked)}
                className="h-4 w-4 accent-[var(--brand-primary)]"
              />
              <span>Meal available</span>
            </label>
            <div className="flex justify-end gap-2">
              <Button
                type="button"
                variant="secondary"
                disabled={savingMenu}
                onClick={() => setEditSlot(null)}
              >
                Cancel
              </Button>
              <Button type="submit" loading={savingMenu}>
                Save Menu
              </Button>
            </div>
          </form>
        )}
      </Modal>
    </div>
  );
}
