import { useCallback, useEffect, useMemo, useState } from "react";
import { ApiError } from "../../api/client";
import { listLeaves } from "../../api/leaves";
import { getMessMenu, getMyMealPreferences, setMealPreference, type MealType } from "../../api/mess";
import { getMyRoom } from "../../api/rooms";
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
  LeaveRequestDto,
  MealDeadlineDto,
  MealPreferenceDto,
  MessMenuEntryDto,
} from "../../types/api";
import {
  MEAL_TYPES,
  WEEKDAYS,
  addDaysToDateString,
  computeIstWallTimeToEpoch,
  formatDateDisplayIST,
  formatDateTimeIST,
  formatDateTimeRangeIST,
  formatDeadlineLabel,
  formatTime12h,
  getTodayDateIST,
  getWeekdayNameFromDate,
} from "../../utils/format";

export function StudentMessPage() {
  const { showToast } = useToast();

  const todayIst = useMemo(() => getTodayDateIST(), []);
  const todayWeekday = useMemo(() => getWeekdayNameFromDate(todayIst), [todayIst]);

  const [selectedDate, setSelectedDate] = useState(todayIst);
  const [loading, setLoading] = useState(true);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);
  const [updatingKey, setUpdatingKey] = useState<string | null>(null);

  const [hasRoom, setHasRoom] = useState(false);
  const [menu, setMenu] = useState<MessMenuEntryDto[]>([]);
  const [deadlines, setDeadlines] = useState<MealDeadlineDto[]>([]);
  const [preferences, setPreferences] = useState<MealPreferenceDto[]>([]);
  const [leaves, setLeaves] = useState<LeaveRequestDto[]>([]);

  // Preference history filters
  const [histFromDate, setHistFromDate] = useState("");
  const [histToDate, setHistToDate] = useState("");
  const [histMealFilter, setHistMealFilter] = useState("");

  const loadData = useCallback(async () => {
    setLoading(true);
    setErrorMsg(null);
    try {
      const [menuRes, prefs, myLeaves, myRoom] = await Promise.all([
        getMessMenu(),
        getMyMealPreferences(),
        listLeaves(),
        getMyRoom(),
      ]);
      setMenu(menuRes.menu);
      setDeadlines(menuRes.deadlines);
      setPreferences(prefs);
      setLeaves(myLeaves);
      setHasRoom(myRoom.hasRoom);
    } catch (err) {
      setErrorMsg(err instanceof ApiError ? err.message : "Unable to load mess information.");
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    void loadData();
  }, [loadData]);

  const menuLookup = useMemo(() => {
    const map = new Map<string, MessMenuEntryDto>();
    for (const entry of menu) {
      map.set(`${entry.weekday}|${entry.meal}`, entry);
    }
    return map;
  }, [menu]);

  const deadlineLookup = useMemo(() => {
    const map = new Map<MealType, MealDeadlineDto>();
    for (const dl of deadlines) {
      map.set(dl.meal, dl);
    }
    return map;
  }, [deadlines]);

  const prefLookup = useMemo(() => {
    const map = new Map<string, MealPreferenceDto>();
    for (const p of preferences) {
      map.set(`${p.mealDate}|${p.meal}`, p);
    }
    return map;
  }, [preferences]);

  const approvedLeaves = useMemo(
    () => leaves.filter((l) => l.status === "Approved"),
    [leaves]
  );

  const isExcludedByApprovedLeave = (serviceEpoch: number, cutoffEpoch: number): LeaveRequestDto | null => {
    if (serviceEpoch <= 0) return null;
    for (const lv of approvedLeaves) {
      // Matches backend: half-open [departureAt, returnAt) AND approved strictly before cutoffAt
      if (lv.departureAt <= serviceEpoch && serviceEpoch < lv.returnAt) {
        if (cutoffEpoch <= 0 || (lv.decidedAt > 0 && lv.decidedAt < cutoffEpoch)) {
          return lv;
        }
      }
    }
    return null;
  };

  const handleSetPreference = async (mealDate: string, meal: MealType, attending: boolean) => {
    const key = `${mealDate}|${meal}`;
    setUpdatingKey(key);
    try {
      const res = await setMealPreference({ mealDate, meal, attending });
      showToast(res.message, "success");
      await loadData();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not update meal preference.", "error");
    } finally {
      setUpdatingKey(null);
    }
  };

  const filteredPreferences = useMemo(() => {
    return [...preferences]
      .sort((a, b) => (a.mealDate === b.mealDate ? b.updatedAt - a.updatedAt : b.mealDate.localeCompare(a.mealDate)))
      .filter((p) => {
        if (histMealFilter && p.meal !== histMealFilter) return false;
        if (histFromDate && p.mealDate < histFromDate) return false;
        if (histToDate && p.mealDate > histToDate) return false;
        return true;
      });
  }, [preferences, histMealFilter, histFromDate, histToDate]);

  const selectedWeekday = getWeekdayNameFromDate(selectedDate);
  const nowEpoch = Math.floor(Date.now() / 1000);

  const historyColumns: TableColumn<MealPreferenceDto>[] = [
    {
      key: "date",
      header: "Meal Date",
      render: (p) => <span className="font-medium text-[var(--text-heading)]">{formatDateDisplayIST(p.mealDate)}</span>,
    },
    {
      key: "meal",
      header: "Meal",
      render: (p) => <span>{p.meal}</span>,
    },
    {
      key: "pref",
      header: "Recorded Preference",
      render: (p) => (
        <Badge variant={p.attending ? "success" : "warning"}>
          {p.attending ? "Attending" : "Skipping"}
        </Badge>
      ),
    },
    {
      key: "updated",
      header: "Updated At (IST)",
      render: (p) => (
        <span className="text-xs text-[var(--text-secondary)]">{formatDateTimeIST(p.updatedAt)}</span>
      ),
    },
  ];

  const dateShortcuts = [
    { label: "Today", value: todayIst },
    { label: "Tomorrow", value: addDaysToDateString(todayIst, 1) },
    { label: formatDateDisplayIST(addDaysToDateString(todayIst, 2)), value: addDaysToDateString(todayIst, 2) },
  ];

  if (loading) {
    return <LoadingIndicator label="Loading mess menu and preferences..." />;
  }

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-[var(--border-subtle)] pb-4">
        <div>
          <h2 className="text-xl font-semibold text-[var(--text-heading)]">Mess Preferences</h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Today is {formatDateDisplayIST(todayIst)} (Asia/Kolkata). Residents attend enabled meals by default unless opting out before cutoff.
          </p>
        </div>
        <Button variant="secondary" size="sm" onClick={() => void loadData()}>
          Refresh
        </Button>
      </div>

      {errorMsg && <AlertBanner variant="danger" title="Error loading mess data" message={errorMsg} />}

      {!hasRoom && (
        <AlertBanner
          variant="warning"
          title="Room allocation required for meal preferences"
          message="You need an active room allocation to opt out of meals and be included in planned hostel meal demand."
        />
      )}

      {/* Upcoming Meals & Preferences Selector */}
      <section className="space-y-4">
        <div className="flex flex-wrap items-end justify-between gap-3">
          <div>
            <h3 className="text-base font-semibold text-[var(--text-heading)]">
              Meal Selections — {formatDateDisplayIST(selectedDate)}
            </h3>
            <p className="text-xs text-[var(--text-secondary)]">
              Choose Skipping only for meals you plan to miss. You can switch back before the cutoff time.
            </p>
          </div>
          <div className="flex flex-wrap items-end gap-2">
            {dateShortcuts.map((btn) => (
              <Button
                key={btn.value}
                size="sm"
                variant={selectedDate === btn.value ? "primary" : "secondary"}
                onClick={() => setSelectedDate(btn.value)}
              >
                {btn.label}
              </Button>
            ))}
            <DateInput
              ariaLabel="Select meal date"
              value={selectedDate}
              onChange={(iso) => {
                if (iso) setSelectedDate(iso);
              }}
              className="w-40"
            />
          </div>
        </div>

        <div className="grid grid-cols-1 gap-4 lg:grid-cols-3">
          {MEAL_TYPES.map((meal) => {
            const slot = menuLookup.get(`${selectedWeekday}|${meal}`);
            const dl = deadlineLookup.get(meal);
            const pref = prefLookup.get(`${selectedDate}|${meal}`);
            const enabled = slot?.enabled ?? true;
            const cutoffEpoch = dl
              ? computeIstWallTimeToEpoch(selectedDate, dl.dayOffset, dl.cutoffTime)
              : 0;
            const serviceEpoch = dl
              ? computeIstWallTimeToEpoch(selectedDate, 0, dl.serviceTime)
              : 0;
            const deadlinePassed = cutoffEpoch > 0 && nowEpoch >= cutoffEpoch;
            const coveringLeave = isExcludedByApprovedLeave(serviceEpoch, cutoffEpoch);
            const isSkipping = pref ? !pref.attending : false;
            const busy = updatingKey === `${selectedDate}|${meal}`;

            let stateLabel = "Attending (Default)";
            let stateVariant: "success" | "warning" | "info" | "neutral" = "success";
            if (!enabled) {
              stateLabel = "Disabled";
              stateVariant = "neutral";
            } else if (coveringLeave) {
              stateLabel = "Excluded (Approved Leave)";
              stateVariant = "info";
            } else if (isSkipping) {
              stateLabel = "Skipping";
              stateVariant = "warning";
            } else if (pref?.attending) {
              stateLabel = "Attending";
              stateVariant = "success";
            }

            const canEdit = hasRoom && enabled && !deadlinePassed && !coveringLeave;

            return (
              <div
                key={meal}
                className="flex flex-col justify-between rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-4 space-y-3"
              >
                <div className="space-y-2">
                  <div className="flex flex-wrap items-start justify-between gap-2">
                    <div>
                      <h4 className="text-base font-semibold text-[var(--text-heading)]">{meal}</h4>
                      <p className="text-xs text-[var(--text-secondary)]">
                        {dl ? `Service: ${formatTime12h(dl.serviceTime)} IST` : "Service time unavailable"}
                      </p>
                    </div>
                    <Badge variant={stateVariant}>{stateLabel}</Badge>
                  </div>

                  <p className="rounded-lg bg-[var(--bg-surface-muted)] px-3 py-2 text-sm text-[var(--text-primary)]">
                    {!enabled
                      ? "Meal service disabled for this slot."
                      : slot?.menuText && slot.menuText !== "Menu not configured"
                        ? slot.menuText
                        : "Menu not configured yet."}
                  </p>

                  <div className="text-xs text-[var(--text-secondary)] space-y-0.5">
                    {dl && (
                      <p>
                        Cutoff: {formatDeadlineLabel(dl.dayOffset, dl.cutoffTime)}
                      </p>
                    )}
                    {deadlinePassed && enabled && (
                      <p className="font-medium text-[var(--status-warning)]">
                        Locked — deadline passed
                      </p>
                    )}
                    {coveringLeave && (
                      <p className="text-[var(--status-info)]">
                        Covered by approved leave {coveringLeave.leaveId} ({formatDateTimeRangeIST(coveringLeave.departureAt, coveringLeave.returnAt)}).
                      </p>
                    )}
                  </div>
                </div>

                <div className="flex flex-wrap gap-2 pt-1">
                  <Button
                    size="sm"
                    variant={!isSkipping && !coveringLeave ? "primary" : "secondary"}
                    disabled={!canEdit || (!isSkipping && pref === undefined) || (pref?.attending === true) || busy}
                    loading={busy && isSkipping}
                    onClick={() => void handleSetPreference(selectedDate, meal, true)}
                  >
                    Attending
                  </Button>
                  <Button
                    size="sm"
                    variant={isSkipping ? "danger" : "secondary"}
                    disabled={!canEdit || isSkipping || busy}
                    loading={busy && !isSkipping}
                    onClick={() => void handleSetPreference(selectedDate, meal, false)}
                  >
                    Skipping
                  </Button>
                </div>
              </div>
            );
          })}
        </div>
      </section>

      {/* Weekly Mess Menu */}
      <section className="space-y-3">
        <div>
          <h3 className="text-base font-semibold text-[var(--text-heading)]">Weekly Mess Menu</h3>
          <p className="text-xs text-[var(--text-secondary)]">
            Live menu configured by the Warden. Today ({todayWeekday}) is highlighted.
          </p>
        </div>

        <div className="overflow-x-auto rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)]">
          <table className="w-full border-collapse text-left text-sm">
            <thead>
              <tr className="border-b border-[var(--border-subtle)] bg-[var(--bg-surface-muted)]">
                <th className="px-4 py-2.5 text-xs font-semibold uppercase tracking-wide text-[var(--text-secondary)]">
                  Day
                </th>
                {MEAL_TYPES.map((meal) => {
                  const dl = deadlineLookup.get(meal);
                  return (
                    <th
                      key={meal}
                      className="px-4 py-2.5 text-xs font-semibold uppercase tracking-wide text-[var(--text-secondary)]"
                    >
                      <span>{meal}</span>
                      {dl && (
                        <span className="ml-1 font-normal normal-case">
                          ({formatTime12h(dl.serviceTime)})
                        </span>
                      )}
                    </th>
                  );
                })}
              </tr>
            </thead>
            <tbody className="divide-y divide-[var(--border-subtle)]">
              {WEEKDAYS.map((day) => {
                const isToday = day === todayWeekday;
                return (
                  <tr
                    key={day}
                    className={isToday ? "bg-[var(--brand-tint)]" : "hover:bg-[var(--bg-hover)]/60"}
                  >
                    <td className="px-4 py-3 font-medium text-[var(--text-heading)] whitespace-nowrap">
                      {day}
                      {isToday && (
                        <Badge variant="info" className="ml-2">
                          Today
                        </Badge>
                      )}
                    </td>
                    {MEAL_TYPES.map((meal) => {
                      const entry = menuLookup.get(`${day}|${meal}`);
                      const isConfigured = entry?.menuText && entry.menuText !== "Menu not configured";
                      return (
                        <td key={meal} className="px-4 py-3 text-[var(--text-primary)]">
                          {entry && !entry.enabled ? (
                            <span className="text-xs italic text-[var(--text-secondary)]">
                              Disabled
                            </span>
                          ) : isConfigured ? (
                            <span>{entry.menuText}</span>
                          ) : (
                            <span className="text-xs text-[var(--text-secondary)]">
                              Menu not configured
                            </span>
                          )}
                        </td>
                      );
                    })}
                  </tr>
                );
              })}
            </tbody>
          </table>
        </div>
      </section>

      {/* Preference History */}
      <section className="space-y-4">
        <div>
          <h3 className="text-base font-semibold text-[var(--text-heading)]">
            Meal Preference History
          </h3>
          <p className="text-xs text-[var(--text-secondary)]">
            Shows your recorded opt-out and restoration choices only. These records are not verified physical meal attendance.
          </p>
        </div>

        <div className="grid grid-cols-1 gap-3 sm:grid-cols-3">
          <DateInput
            label="From date"
            value={histFromDate}
            onChange={(iso) => setHistFromDate(iso)}
          />
          <DateInput
            label="To date"
            value={histToDate}
            onChange={(iso) => setHistToDate(iso)}
          />
          <Select
            label="Meal"
            value={histMealFilter}
            onChange={(e) => setHistMealFilter(e.target.value)}
            options={[
              { value: "", label: "All meals" },
              { value: "Breakfast", label: "Breakfast" },
              { value: "Lunch", label: "Lunch" },
              { value: "Dinner", label: "Dinner" },
            ]}
          />
        </div>

        <DataTable
          columns={historyColumns}
          data={filteredPreferences}
          rowKey={(p) => `${p.mealDate}|${p.meal}`}
          emptyTitle="No recorded preference changes"
          emptyDescription="By default you are attending enabled meals. Any opt-outs or cancellations will appear here."
        />
      </section>
    </div>
  );
}
