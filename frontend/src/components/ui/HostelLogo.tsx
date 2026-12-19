export function HostelLogo({
  size = 32,
  showSubtleBg = true,
}: {
  size?: number;
  showSubtleBg?: boolean;
}) {
  return (
    <svg
      width={size}
      height={size}
      viewBox="0 0 32 32"
      fill="none"
      aria-hidden="true"
      className="shrink-0"
    >
      {showSubtleBg && (
        <rect width="32" height="32" rx="7" fill="var(--brand-primary)" />
      )}
      <path
        d="M6.5 14L16 7L25.5 14"
        stroke="#FFFFFF"
        strokeWidth="2"
        strokeLinecap="round"
        strokeLinejoin="round"
      />
      <path
        d="M9 12.5V24.5H23V12.5"
        stroke="#FFFFFF"
        strokeWidth="1.9"
        strokeLinecap="round"
        strokeLinejoin="round"
      />
      <rect x="11.5" y="14.5" width="2.8" height="2.8" rx="0.5" fill="#DBEAFE" />
      <rect x="17.7" y="14.5" width="2.8" height="2.8" rx="0.5" fill="#DBEAFE" />
      <path
        d="M14.2 24.5V19.8C14.2 19.5 14.4 19.3 14.7 19.3H17.3C17.6 19.3 17.8 19.5 17.8 19.8V24.5"
        stroke="#FFFFFF"
        strokeWidth="1.8"
        strokeLinecap="round"
      />
    </svg>
  );
}
