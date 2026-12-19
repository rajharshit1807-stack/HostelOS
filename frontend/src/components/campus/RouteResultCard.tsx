import { ArrowRight, Clock, Navigation, Route } from "lucide-react";
import { AlertBanner, Badge } from "../ui";
import type { ShortestPathResultDto } from "../../types/api";

// Approximate walking pace (1.2 m/s = 72 m/min), displayed as an estimate only.
const APPROX_WALKING_METRES_PER_MIN = 72;

export function RouteResultCard({ route }: { route: ShortestPathResultDto }) {
  if (!route.reachable || route.path.length === 0) {
    return (
      <AlertBanner
        variant="warning"
        title="No route available"
        message={
          route.errorMessage ||
          "The selected locations are not connected by any available campus pathway."
        }
      />
    );
  }

  const approxMinutes =
    route.totalDistanceMetres > 0
      ? Math.max(1, Math.round(route.totalDistanceMetres / APPROX_WALKING_METRES_PER_MIN))
      : 0;
  const isSameLocation = route.path.length === 1;
  const startName = route.path[0].name;
  const endName = route.path[route.path.length - 1].name;

  return (
    <div className="rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5 space-y-4">
      <div className="flex flex-wrap items-start justify-between gap-3 border-b border-[var(--border-subtle)] pb-3">
        <div className="space-y-0.5">
          <div className="flex items-center gap-2 text-sm font-semibold text-[var(--text-heading)]">
            <Navigation className="h-4 w-4 shrink-0 text-[var(--brand-primary)]" aria-hidden="true" />
            <span>{isSameLocation ? `Already at ${startName}` : `${startName} → ${endName}`}</span>
          </div>
          <p className="text-xs text-[var(--text-secondary)]">
            {isSameLocation
              ? "Your starting location and destination are the same."
              : route.path.length === 2
                ? "Direct pathway with no intermediate stops."
                : `${route.path.length - 2} intermediate stop${route.path.length - 2 === 1 ? "" : "s"} along the shortest route.`}
          </p>
        </div>

        <div className="flex flex-wrap items-center gap-2">
          <Badge variant="info">
            <span className="inline-flex items-center gap-1">
              <Route className="h-3.5 w-3.5" aria-hidden="true" />
              {route.totalDistanceMetres} m total
            </span>
          </Badge>
          {approxMinutes > 0 && (
            <Badge variant="neutral">
              <span className="inline-flex items-center gap-1">
                <Clock className="h-3.5 w-3.5" aria-hidden="true" />
                ~{approxMinutes} min walk
              </span>
            </Badge>
          )}
        </div>
      </div>

      <ol aria-label="Step-by-step route" className="space-y-2">
        {route.path.map((step, idx) => {
          const isStart = idx === 0;
          const isEnd = !isSameLocation && idx === route.path.length - 1;
          const prevCumulative = idx > 0 ? route.path[idx - 1].cumulativeDistanceMetres : 0;
          const segmentDist = step.cumulativeDistanceMetres - prevCumulative;

          return (
            <li key={`${step.nodeId}-${idx}`} className="flex flex-col gap-1.5">
              {idx > 0 && (
                <div className="flex items-center gap-1.5 pl-3 text-xs text-[var(--text-secondary)]">
                  <ArrowRight className="h-3.5 w-3.5 text-[var(--brand-primary)]" aria-hidden="true" />
                  <span className="font-medium text-[var(--text-primary)]">{segmentDist} m</span>
                  <span>to next location</span>
                </div>
              )}
              <div
                className={`flex flex-wrap items-center justify-between gap-2 rounded-md border px-3.5 py-2.5 text-sm ${
                  isStart
                    ? "border-[var(--brand-primary)] bg-[var(--brand-tint)]"
                    : isEnd
                      ? "border-[var(--status-success)] bg-[var(--status-success-bg)]"
                      : "border-[var(--border-subtle)] bg-[var(--bg-surface-muted)]"
                }`}
              >
                <div className="flex flex-wrap items-center gap-2">
                  <span className="inline-flex h-5 w-5 items-center justify-center rounded-full bg-[var(--bg-surface)] text-[11px] font-semibold text-[var(--text-heading)] border border-[var(--border-subtle)]">
                    {idx + 1}
                  </span>
                  <span className="font-medium text-[var(--text-heading)]">{step.name}</span>
                  <span className="text-xs text-[var(--text-secondary)]">{step.type}</span>
                  {isStart && <Badge variant="info">Start</Badge>}
                  {isEnd && <Badge variant="success">Destination</Badge>}
                </div>
                <span className="text-xs font-medium text-[var(--text-secondary)]">
                  {idx === 0 ? "0 m" : `${step.cumulativeDistanceMetres} m cumulative`}
                </span>
              </div>
            </li>
          );
        })}
      </ol>

      {approxMinutes > 0 && (
        <p className="text-[11px] text-[var(--text-secondary)]">
          Walking time is an approximate estimate (~1.2 m/s).
        </p>
      )}
    </div>
  );
}
