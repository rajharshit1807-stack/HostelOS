import { useId, useState, type InputHTMLAttributes } from "react";
import { Eye, EyeOff } from "lucide-react";

interface InputProps extends InputHTMLAttributes<HTMLInputElement> {
  label: string;
  error?: string;
  hint?: string;
  allowPasswordToggle?: boolean;
}

export function Input({
  label,
  error,
  hint,
  type = "text",
  allowPasswordToggle = false,
  id,
  className = "",
  ...rest
}: InputProps) {
  const autoId = useId();
  const inputId = id ?? autoId;
  const [visible, setVisible] = useState(false);

  const effectiveType =
    type === "password" && allowPasswordToggle ? (visible ? "text" : "password") : type;

  return (
    <div className="space-y-1.5">
      <label
        htmlFor={inputId}
        className="block text-sm font-medium text-[var(--text-primary)]"
      >
        {label}
      </label>
      <div className="relative">
        <input
          id={inputId}
          type={effectiveType}
          aria-invalid={error ? "true" : undefined}
          className={`w-full rounded-lg border ${
            error ? "border-[var(--status-danger)]" : "border-[var(--border-subtle)]"
          } bg-[var(--bg-surface)] px-3.5 py-2 text-sm text-[var(--text-primary)] placeholder:text-[var(--text-secondary)]/70 transition-colors focus:border-[var(--brand-primary)] ${
            type === "password" && allowPasswordToggle ? "pr-10" : ""
          } ${className}`}
          {...rest}
        />
        {type === "password" && allowPasswordToggle && (
          <button
            type="button"
            onClick={() => setVisible((v) => !v)}
            aria-label={visible ? "Hide password" : "Show password"}
            className="absolute right-2.5 top-1/2 -translate-y-1/2 rounded p-1 text-[var(--text-secondary)] hover:text-[var(--text-primary)] cursor-pointer"
          >
            {visible ? <EyeOff className="h-4 w-4" /> : <Eye className="h-4 w-4" />}
          </button>
        )}
      </div>
      {hint && !error && (
        <p className="text-xs text-[var(--text-secondary)]">{hint}</p>
      )}
      {error && (
        <p role="alert" className="text-xs text-[var(--status-danger)]">
          {error}
        </p>
      )}
    </div>
  );
}
