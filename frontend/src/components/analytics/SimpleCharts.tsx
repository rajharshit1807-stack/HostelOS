export interface BarItem {
  label: string;
  value: number;
  hint?: string;
  colorClass?: string;
}

export function StatCard({
  label,
  value,
  subtext,
  tone = "default",
}: {
  label: string;
  value: string | number;
  subtext?: string;
  tone?: "default" | "primary" | "success" | "warning" | "danger";
}) {
  const valueTone =
    tone === "primary"
      ? "text-[var(--brand-primary)]"
      : tone === "success"
        ? "text-[var(--status-success)]"
        : tone === "warning"
          ? "text-[var(--status-warning)]"
          : tone === "danger"
            ? "text-[var(--status-danger)]"
            : "text-[var(--text-heading)]";

  return (
    <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] px-4 py-3.5">
      <p className="text-xs font-medium text-[var(--text-secondary)]">{label}</p>
      <p className={`mt-1 text-2xl font-semibold tabular-nums ${valueTone}`}>{value}</p>
      {subtext && <p className="mt-1 text-xs text-[var(--text-secondary)]">{subtext}</p>}
    </div>
  );
}

export function HorizontalBarChart({
  title,
  subtitle,
  items,
  totalOverride,
  emptyMessage = "No data available for this selection.",
}: {
  title: string;
  subtitle?: string;
  items: BarItem[];
  totalOverride?: number;
  emptyMessage?: string;
}) {
  const maxVal = Math.max(...items.map((i) => i.value), 0);
  const sumVal = totalOverride ?? items.reduce((acc, i) => acc + i.value, 0);

  return (
    <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5 space-y-4">
      <div>
        <h4 className="text-sm font-semibold text-[var(--text-heading)]">{title}</h4>
        {subtitle && <p className="mt-0.5 text-xs text-[var(--text-secondary)]">{subtitle}</p>}
      </div>

      {items.length === 0 || (maxVal === 0 && sumVal === 0) ? (
        <p className="py-4 text-xs text-[var(--text-secondary)]">{emptyMessage}</p>
      ) : (
        <div className="space-y-3">
          {items.map((item) => {
            const widthPct = maxVal > 0 ? Math.max(item.value > 0 ? 3 : 0, (item.value / maxVal) * 100) : 0;
            const sharePct = sumVal > 0 ? ((item.value / sumVal) * 100).toFixed(1) : null;
            return (
              <div key={item.label} className="space-y-1">
                <div className="flex items-baseline justify-between gap-2 text-xs">
                  <span className="font-medium text-[var(--text-primary)]">{item.label}</span>
                  <span className="tabular-nums text-[var(--text-secondary)]">
                    <span className="font-semibold text-[var(--text-heading)]">{item.value}</span>
                    {sharePct !== null ? ` (${sharePct}%)` : ""}
                    {item.hint ? ` • ${item.hint}` : ""}
                  </span>
                </div>
                <div className="h-2.5 w-full overflow-hidden rounded-full bg-[var(--bg-surface-muted)]">
                  <div
                    className={`h-full rounded-full transition-all duration-300 ${
                      item.colorClass ?? "bg-[var(--brand-primary)]"
                    }`}
                    style={{ width: `${widthPct}%` }}
                  />
                </div>
              </div>
            );
          })}
        </div>
      )}
    </div>
  );
}

export function StackedProgressBar({
  title,
  segments,
  total,
  emptyMessage = "No records yet.",
}: {
  title: string;
  segments: { label: string; value: number; colorClass: string }[];
  total: number;
  emptyMessage?: string;
}) {
  return (
    <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5 space-y-3">
      <div className="flex items-baseline justify-between gap-2">
        <h4 className="text-sm font-semibold text-[var(--text-heading)]">{title}</h4>
        <span className="text-xs tabular-nums text-[var(--text-secondary)]">Total: {total}</span>
      </div>

      {total <= 0 ? (
        <p className="py-2 text-xs text-[var(--text-secondary)]">{emptyMessage}</p>
      ) : (
        <>
          <div className="flex h-3.5 w-full overflow-hidden rounded-full bg-[var(--bg-surface-muted)]">
            {segments.map((seg) => {
              if (seg.value <= 0) return null;
              const pct = (seg.value / total) * 100;
              return (
                <div
                  key={seg.label}
                  className={seg.colorClass}
                  style={{ width: `${pct}%` }}
                  title={`${seg.label}: ${seg.value} (${pct.toFixed(1)}%)`}
                />
              );
            })}
          </div>
          <div className="flex flex-wrap gap-x-4 gap-y-1.5 text-xs">
            {segments.map((seg) => {
              const pct = total > 0 ? ((seg.value / total) * 100).toFixed(1) : "0.0";
              return (
                <span key={seg.label} className="inline-flex items-center gap-1.5 text-[var(--text-secondary)]">
                  <span className={`h-2.5 w-2.5 rounded-sm ${seg.colorClass}`} aria-hidden="true" />
                  <span className="text-[var(--text-primary)]">{seg.label}:</span>
                  <span className="font-semibold tabular-nums text-[var(--text-heading)]">{seg.value}</span>
                  <span>({pct}%)</span>
                </span>
              );
            })}
          </div>
        </>
      )}
    </div>
  );
}

export interface VerticalTrendPoint {
  label: string;
  value: number;
  tooltip: string;
}

export function VerticalBarTrendChart({
  title,
  subtitle,
  points,
  emptyMessage = "No daily trend data for this range.",
}: {
  title: string;
  subtitle?: string;
  points: VerticalTrendPoint[];
  emptyMessage?: string;
}) {
  const maxVal = Math.max(...points.map((p) => p.value), 0);

  return (
    <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5 space-y-4">
      <div>
        <h4 className="text-sm font-semibold text-[var(--text-heading)]">{title}</h4>
        {subtitle && <p className="mt-0.5 text-xs text-[var(--text-secondary)]">{subtitle}</p>}
      </div>

      {points.length === 0 || maxVal === 0 ? (
        <p className="py-6 text-xs text-[var(--text-secondary)]">{emptyMessage}</p>
      ) : (
        <div className="overflow-x-auto pb-2">
          <div
            className="flex items-end gap-2 min-w-max h-44 pt-6 border-b border-[var(--border-subtle)]"
            role="list"
            aria-label={title}
          >
            {points.map((pt) => {
              const barPct = Math.max(pt.value > 0 ? 6 : 0, (pt.value / maxVal) * 100);
              return (
                <div
                  key={pt.label}
                  role="listitem"
                  title={pt.tooltip}
                  className="flex w-14 flex-col items-center justify-end h-full gap-1"
                >
                  <span className="text-[11px] font-medium tabular-nums text-[var(--text-heading)]">
                    {pt.value}
                  </span>
                  <div className="flex w-7 flex-1 items-end">
                    <div
                      className="w-full rounded-t bg-[var(--brand-primary)] transition-all duration-300"
                      style={{ height: `${barPct}%` }}
                    />
                  </div>
                </div>
              );
            })}
          </div>
          <div className="mt-1.5 flex gap-2 min-w-max">
            {points.map((pt) => (
              <span
                key={`lbl-${pt.label}`}
                className="w-14 text-center text-[10px] leading-tight text-[var(--text-secondary)]"
              >
                {pt.label}
              </span>
            ))}
          </div>
        </div>
      )}
    </div>
  );
}
