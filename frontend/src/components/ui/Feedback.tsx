import type { ReactNode } from "react";
import { AlertTriangle, CheckCircle2, Info, XCircle } from "lucide-react";

type BadgeVariant = "neutral" | "info" | "success" | "warning" | "danger";

const badgeStyles: Record<BadgeVariant, string> = {
  neutral:
    "bg-[var(--bg-surface-muted)] text-[var(--text-secondary)] border-[var(--border-subtle)]",
  info: "bg-[var(--status-info-bg)] text-[var(--status-info)] border-transparent",
  success:
    "bg-[var(--status-success-bg)] text-[var(--status-success)] border-transparent",
  warning:
    "bg-[var(--status-warning-bg)] text-[var(--status-warning)] border-transparent",
  danger:
    "bg-[var(--status-danger-bg)] text-[var(--status-danger)] border-transparent",
};

export function Badge({
  variant = "neutral",
  children,
  className = "",
}: {
  variant?: BadgeVariant;
  children: ReactNode;
  className?: string;
}) {
  return (
    <span
      className={`inline-flex items-center rounded-md border px-2 py-0.5 text-xs font-medium ${badgeStyles[variant]} ${className}`}
    >
      {children}
    </span>
  );
}

type AlertVariant = "info" | "success" | "warning" | "danger";

const alertStyles: Record<AlertVariant, { container: string; iconColor: string; Icon: typeof Info }> = {
  info: {
    container: "border-[var(--status-info)]/40 bg-[var(--status-info-bg)]",
    iconColor: "text-[var(--status-info)]",
    Icon: Info,
  },
  success: {
    container: "border-[var(--status-success)]/40 bg-[var(--status-success-bg)]",
    iconColor: "text-[var(--status-success)]",
    Icon: CheckCircle2,
  },
  warning: {
    container: "border-[var(--status-warning)]/40 bg-[var(--status-warning-bg)]",
    iconColor: "text-[var(--status-warning)]",
    Icon: AlertTriangle,
  },
  danger: {
    container: "border-[var(--status-danger)]/40 bg-[var(--status-danger-bg)]",
    iconColor: "text-[var(--status-danger)]",
    Icon: XCircle,
  },
};

export function AlertBanner({
  variant = "info",
  title,
  message,
  action,
  className = "",
}: {
  variant?: AlertVariant;
  title?: string;
  message: string;
  action?: ReactNode;
  className?: string;
}) {
  const { container, iconColor, Icon } = alertStyles[variant];
  return (
    <div
      role={variant === "danger" ? "alert" : "status"}
      className={`flex items-start gap-3 rounded-lg border px-4 py-3 text-sm ${container} ${className}`}
    >
      <Icon className={`mt-0.5 h-4 w-4 shrink-0 ${iconColor}`} aria-hidden="true" />
      <div className="flex-1">
        {title && <p className="font-semibold text-[var(--text-heading)]">{title}</p>}
        <p className="text-[var(--text-primary)]">{message}</p>
      </div>
      {action && <div className="shrink-0">{action}</div>}
    </div>
  );
}
