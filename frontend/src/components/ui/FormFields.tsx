import { useId, type SelectHTMLAttributes, type TextareaHTMLAttributes } from "react";

interface SelectOption {
  value: string;
  label: string;
  disabled?: boolean;
}

interface SelectProps extends SelectHTMLAttributes<HTMLSelectElement> {
  label: string;
  options: SelectOption[];
  error?: string;
}

export function Select({ label, options, error, id, className = "", ...rest }: SelectProps) {
  const autoId = useId();
  const selectId = id ?? autoId;

  return (
    <div className="space-y-1.5">
      <label
        htmlFor={selectId}
        className="block text-sm font-medium text-[var(--text-primary)]"
      >
        {label}
      </label>
      <select
        id={selectId}
        aria-invalid={error ? "true" : undefined}
        className={`w-full rounded-lg border ${
          error ? "border-[var(--status-danger)]" : "border-[var(--border-subtle)]"
        } bg-[var(--bg-surface)] px-3.5 py-2 text-sm text-[var(--text-primary)] transition-colors focus:border-[var(--brand-primary)] ${className}`}
        {...rest}
      >
        {options.map((opt) => (
          <option key={opt.value} value={opt.value} disabled={opt.disabled}>
            {opt.label}
          </option>
        ))}
      </select>
      {error && (
        <p role="alert" className="text-xs text-[var(--status-danger)]">
          {error}
        </p>
      )}
    </div>
  );
}

interface TextareaProps extends TextareaHTMLAttributes<HTMLTextAreaElement> {
  label: string;
  error?: string;
}

export function Textarea({ label, error, id, className = "", rows = 3, ...rest }: TextareaProps) {
  const autoId = useId();
  const areaId = id ?? autoId;

  return (
    <div className="space-y-1.5">
      <label
        htmlFor={areaId}
        className="block text-sm font-medium text-[var(--text-primary)]"
      >
        {label}
      </label>
      <textarea
        id={areaId}
        rows={rows}
        aria-invalid={error ? "true" : undefined}
        className={`w-full rounded-lg border ${
          error ? "border-[var(--status-danger)]" : "border-[var(--border-subtle)]"
        } bg-[var(--bg-surface)] px-3.5 py-2 text-sm text-[var(--text-primary)] placeholder:text-[var(--text-secondary)]/70 transition-colors focus:border-[var(--brand-primary)] ${className}`}
        {...rest}
      />
      {error && (
        <p role="alert" className="text-xs text-[var(--status-danger)]">
          {error}
        </p>
      )}
    </div>
  );
}
