export const IST_TIMEZONE = "Asia/Kolkata";
export const IST_OFFSET_MINUTES = 330;

export const WEEKDAYS = [
  "Monday",
  "Tuesday",
  "Wednesday",
  "Thursday",
  "Friday",
  "Saturday",
  "Sunday",
] as const;

export const MEAL_TYPES = ["Breakfast", "Lunch", "Dinner"] as const;

function pad2(n: number): string {
  return String(n).padStart(2, "0");
}

function getIstParts(epochSeconds: number): {
  year: number;
  month: number;
  day: number;
  hour24: number;
  minute: number;
} | null {
  if (!epochSeconds || epochSeconds <= 0 || !Number.isFinite(epochSeconds)) {
    return null;
  }
  // Shift UTC epoch by fixed IST offset (+05:30; India observes no DST)
  const istDate = new Date((epochSeconds + IST_OFFSET_MINUTES * 60) * 1000);
  if (Number.isNaN(istDate.getTime())) {
    return null;
  }
  return {
    year: istDate.getUTCFullYear(),
    month: istDate.getUTCMonth() + 1,
    day: istDate.getUTCDate(),
    hour24: istDate.getUTCHours(),
    minute: istDate.getUTCMinutes(),
  };
}

/** Formats epoch seconds as DD-MM-YYYY in Asia/Kolkata (IST). */
export function formatDateIST(epochSeconds: number): string {
  const p = getIstParts(epochSeconds);
  if (!p) return "—";
  return `${pad2(p.day)}-${pad2(p.month)}-${p.year}`;
}

/** Formats account/member creation dates consistently as DD-MM-YYYY (IST). */
export function formatMemberDate(epochSeconds: number): string {
  return formatDateIST(epochSeconds);
}

/** Formats epoch seconds as hh:mm AM/PM in Asia/Kolkata (IST). */
export function formatTimeIST(epochSeconds: number): string {
  const p = getIstParts(epochSeconds);
  if (!p) return "—";
  const suffix = p.hour24 >= 12 ? "PM" : "AM";
  const h12 = p.hour24 % 12 === 0 ? 12 : p.hour24 % 12;
  return `${pad2(h12)}:${pad2(p.minute)} ${suffix}`;
}

/** Formats epoch seconds as DD-MM-YYYY, hh:mm AM/PM in Asia/Kolkata (IST). */
export function formatDateTimeIST(epochSeconds: number): string {
  const p = getIstParts(epochSeconds);
  if (!p) return "—";
  const suffix = p.hour24 >= 12 ? "PM" : "AM";
  const h12 = p.hour24 % 12 === 0 ? 12 : p.hour24 % 12;
  return `${pad2(p.day)}-${pad2(p.month)}-${p.year}, ${pad2(h12)}:${pad2(p.minute)} ${suffix}`;
}

/** Formats a canonical YYYY-MM-DD date string as DD-MM-YYYY. */
export function formatDateDisplayIST(ymd: string): string {
  if (!ymd) return "—";
  const match = /^(\d{4})-(\d{2})-(\d{2})$/.exec(ymd.trim());
  if (!match) return ymd;
  return `${match[3]}-${match[2]}-${match[1]}`;
}

/** Formats an ISO YYYY-MM-DD range as "DD-MM-YYYY to DD-MM-YYYY". */
export function formatDateRangeIST(fromYmd: string, toYmd: string): string {
  return `${formatDateDisplayIST(fromYmd)} to ${formatDateDisplayIST(toYmd)}`;
}

/** Formats an epoch timestamp range as "DD-MM-YYYY, hh:mm AM/PM to DD-MM-YYYY, hh:mm AM/PM". */
export function formatDateTimeRangeIST(fromEpoch: number, toEpoch: number): string {
  return `${formatDateTimeIST(fromEpoch)} to ${formatDateTimeIST(toEpoch)}`;
}

/** Converts canonical YYYY-MM-DD into DD-MM-YYYY for text inputs. */
export function isoToDdMmYyyy(ymd: string): string {
  if (!ymd) return "";
  const match = /^(\d{4})-(\d{2})-(\d{2})$/.exec(ymd.trim());
  if (!match) return "";
  return `${match[3]}-${match[2]}-${match[1]}`;
}

/** Strictly parses and validates DD-MM-YYYY (including real calendar days & leap years) to YYYY-MM-DD. */
export function parseDdMmYyyyToIso(input: string): string | null {
  const match = /^(\d{2})-(\d{2})-(\d{4})$/.exec(input.trim());
  if (!match) return null;
  const day = Number(match[1]);
  const month = Number(match[2]);
  const year = Number(match[3]);
  if (year < 1900 || year > 2100 || month < 1 || month > 12 || day < 1 || day > 31) {
    return null;
  }
  const check = new Date(Date.UTC(year, month - 1, day));
  if (
    check.getUTCFullYear() !== year ||
    check.getUTCMonth() !== month - 1 ||
    check.getUTCDate() !== day
  ) {
    return null;
  }
  return `${year}-${pad2(month)}-${pad2(day)}`;
}

/** Formats 24-hour HH:mm string as hh:mm AM/PM (two-digit hour, uppercase AM/PM). */
export function formatTime12h(hhmm: string): string {
  const [hStr, mStr] = hhmm.split(":");
  const h = Number(hStr);
  const m = Number(mStr);
  if (Number.isNaN(h) || Number.isNaN(m) || h < 0 || h > 23 || m < 0 || m > 59) {
    return hhmm;
  }
  const suffix = h >= 12 ? "PM" : "AM";
  const h12 = h % 12 === 0 ? 12 : h % 12;
  return `${pad2(h12)}:${pad2(m)} ${suffix}`;
}

export function formatDurationSeconds(seconds: number): string {
  if (!seconds || seconds <= 0) {
    return "—";
  }
  const totalMinutes = Math.floor(seconds / 60);
  if (totalMinutes < 1) {
    return `${seconds}s`;
  }
  const days = Math.floor(totalMinutes / (60 * 24));
  const hours = Math.floor((totalMinutes % (60 * 24)) / 60);
  const mins = totalMinutes % 60;
  const parts: string[] = [];
  if (days > 0) parts.push(`${days}d`);
  if (hours > 0) parts.push(`${hours}h`);
  if (mins > 0 && days === 0) parts.push(`${mins}m`);
  return parts.join(" ") || "0m";
}

/** Returns current date in Asia/Kolkata as canonical YYYY-MM-DD (for API calls & internal state). */
export function getTodayDateIST(): string {
  const p = getIstParts(Math.floor(Date.now() / 1000));
  if (!p) return "";
  return `${p.year}-${pad2(p.month)}-${pad2(p.day)}`;
}

export function addDaysToDateString(ymd: string, deltaDays: number): string {
  const parts = ymd.split("-").map(Number);
  if (parts.length !== 3 || parts.some((n) => Number.isNaN(n))) {
    return ymd;
  }
  const utcMs = Date.UTC(parts[0], parts[1] - 1, parts[2] + deltaDays);
  const d = new Date(utcMs);
  return `${d.getUTCFullYear()}-${pad2(d.getUTCMonth() + 1)}-${pad2(d.getUTCDate())}`;
}

export function getWeekdayNameFromDate(ymd: string): string {
  const parts = ymd.split("-").map(Number);
  if (parts.length !== 3 || parts.some((n) => Number.isNaN(n))) {
    return "";
  }
  const dayIndex = new Date(Date.UTC(parts[0], parts[1] - 1, parts[2])).getUTCDay();
  return dayIndex === 0 ? "Sunday" : WEEKDAYS[dayIndex - 1];
}

export function computeIstWallTimeToEpoch(
  ymd: string,
  dayOffset: number,
  hhmm: string
): number {
  const [y, m, d] = ymd.split("-").map(Number);
  const [hh, mm] = hhmm.split(":").map(Number);
  if ([y, m, d, hh, mm].some((n) => Number.isNaN(n))) {
    return 0;
  }
  const utcMs = Date.UTC(y, m - 1, d + dayOffset, hh, mm, 0) - IST_OFFSET_MINUTES * 60_000;
  return Math.floor(utcMs / 1000);
}

export function istDateTimeInputToEpochSeconds(localInput: string): number {
  if (!localInput || !localInput.includes("T")) {
    return 0;
  }
  const [datePart, timePart] = localInput.split("T");
  const [y, m, d] = datePart.split("-").map(Number);
  const [hh, mm] = timePart.split(":").map(Number);
  if ([y, m, d, hh, mm].some((n) => Number.isNaN(n))) {
    return 0;
  }
  const utcMs = Date.UTC(y, m - 1, d, hh, mm, 0) - IST_OFFSET_MINUTES * 60_000;
  return Math.floor(utcMs / 1000);
}

export function epochSecondsToIstDateTimeInput(epochSeconds: number): string {
  const p = getIstParts(epochSeconds);
  if (!p) return "";
  return `${p.year}-${pad2(p.month)}-${pad2(p.day)}T${pad2(p.hour24)}:${pad2(p.minute)}`;
}

export type Meridiem = "AM" | "PM";

export interface SplitIstDateTime {
  date: string;     // Canonical YYYY-MM-DD (displayed as DD-MM-YYYY via DateInput)
  hour12: string;   // "1" .. "12"
  minute: string;   // "00" .. "59"
  meridiem: Meridiem;
}

export function splitIstDateTimeToEpochSeconds(parts: SplitIstDateTime): number {
  if (!parts.date || !/^\d{4}-\d{2}-\d{2}$/.test(parts.date)) {
    return 0;
  }
  const [y, m, d] = parts.date.split("-").map(Number);
  const h12 = Number(parts.hour12);
  const mm = Number(parts.minute);
  if (
    [y, m, d, h12, mm].some((n) => Number.isNaN(n)) ||
    h12 < 1 ||
    h12 > 12 ||
    mm < 0 ||
    mm > 59
  ) {
    return 0;
  }
  let h24 = h12 % 12;
  if (parts.meridiem === "PM") {
    h24 += 12;
  }
  const utcMs = Date.UTC(y, m - 1, d, h24, mm, 0) - IST_OFFSET_MINUTES * 60_000;
  return Math.floor(utcMs / 1000);
}

export function epochSecondsToSplitIstDateTime(epochSeconds: number): SplitIstDateTime {
  const p = getIstParts(epochSeconds);
  if (!p) {
    return { date: "", hour12: "9", minute: "00", meridiem: "AM" };
  }
  const meridiem: Meridiem = p.hour24 >= 12 ? "PM" : "AM";
  const h12 = p.hour24 % 12 === 0 ? 12 : p.hour24 % 12;
  return {
    date: `${p.year}-${pad2(p.month)}-${pad2(p.day)}`,
    hour12: String(h12),
    minute: pad2(p.minute),
    meridiem,
  };
}

export function formatDeadlineLabel(dayOffset: number, cutoffTime: string): string {
  const timeText = formatTime12h(cutoffTime);
  if (dayOffset === -1) {
    return `Previous day, ${timeText} IST`;
  }
  if (dayOffset === 0) {
    return `Same day, ${timeText} IST`;
  }
  return `${dayOffset}d offset, ${timeText} IST`;
}
