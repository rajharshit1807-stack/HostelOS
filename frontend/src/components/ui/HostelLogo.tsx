import logoUrl from "../../assets/hostelos-logo.svg";

export function HostelLogo({
  size = 32,
  className = "",
}: {
  size?: number;
  className?: string;
}) {
  return (
    <img
      src={logoUrl}
      width={size}
      height={size}
      alt=""
      aria-hidden="true"
      className={`shrink-0 select-none ${className}`}
    />
  );
}

export function HostelBrand({
  size = 32,
  surface = "auto",
  subtitle,
  showTagline = false,
  compact = false,
}: {
  size?: number;
  surface?: "auto" | "dark";
  subtitle?: string;
  showTagline?: boolean;
  compact?: boolean;
}) {
  const hostelColor =
    surface === "dark" ? "text-white" : "text-[#0F172A] dark:text-white";
  const osColor =
    surface === "dark" ? "text-[#60A5FA]" : "text-[#2563EB] dark:text-[#60A5FA]";
  const subtitleColor =
    surface === "dark" ? "text-[#CBD5E1]" : "text-[var(--text-secondary)]";

  return (
    <div className={`flex items-center gap-2.5 min-w-0 ${compact ? "gap-2" : ""}`}>
      <HostelLogo size={size} />
      <div className="min-w-0 leading-tight">
        <span
          className={`block truncate font-bold tracking-tight ${
            compact ? "text-sm" : "text-base"
          }`}
        >
          <span className={hostelColor}>Hostel</span>
          <span className={osColor}>OS</span>
        </span>
        {(subtitle || showTagline) && (
          <p className={`truncate text-[11px] leading-snug ${subtitleColor}`}>
            {subtitle ?? "Smart Hostel Management"}
          </p>
        )}
      </div>
    </div>
  );
}
