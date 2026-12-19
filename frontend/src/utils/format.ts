export function formatMemberDate(epochSeconds: number): string {
  if (!epochSeconds || epochSeconds <= 0) {
    return "—";
  }
  try {
    return new Intl.DateTimeFormat("en-IN", {
      year: "numeric",
      month: "short",
      day: "numeric",
      timeZone: "Asia/Kolkata",
    }).format(new Date(epochSeconds * 1000));
  } catch {
    return "—";
  }
}

export function formatDateTimeIST(epochSeconds: number): string {
  if (!epochSeconds || epochSeconds <= 0) {
    return "—";
  }
  try {
    return new Intl.DateTimeFormat("en-IN", {
      year: "numeric",
      month: "short",
      day: "numeric",
      hour: "2-digit",
      minute: "2-digit",
      hour12: true,
      timeZone: "Asia/Kolkata",
    }).format(new Date(epochSeconds * 1000));
  } catch {
    return "—";
  }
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
