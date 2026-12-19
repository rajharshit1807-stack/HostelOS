import { useEffect, useId, useRef, useState } from "react";
import { Calendar } from "lucide-react";
import { isoToDdMmYyyy, parseDdMmYyyyToIso } from "../../utils/format";

export interface DateInputProps {
  id?: string;
  label?: string;
  ariaLabel?: string;
  value: string; // Canonical YYYY-MM-DD (or "")
  onChange: (isoDate: string) => void;
  required?: boolean;
  disabled?: boolean;
  hint?: string;
  className?: string;
}

function maskDigitsToDdMmYyyy(raw: string): string {
  const digits = raw.replace(/\D/g, "").slice(0, 8);
  if (digits.length <= 2) return digits;
  if (digits.length <= 4) return `${digits.slice(0, 2)}-${digits.slice(2)}`;
  return `${digits.slice(0, 2)}-${digits.slice(2, 4)}-${digits.slice(4)}`;
}

/**
 * Locale-independent date input that ALWAYS displays and accepts DD-MM-YYYY,
 * while exposing a native calendar picker button and emitting canonical YYYY-MM-DD.
 */
export function DateInput({
  id,
  label,
  ariaLabel,
  value,
  onChange,
  required = false,
  disabled = false,
  hint,
  className = "",
}: DateInputProps) {
  const generatedId = useId();
  const inputId = id ?? generatedId;
  const nativePickerRef = useRef<HTMLInputElement>(null);

  const [displayText, setDisplayText] = useState<string>(() => isoToDdMmYyyy(value));
  const [invalidMsg, setInvalidMsg] = useState<string | null>(null);

  useEffect(() => {
    setDisplayText(isoToDdMmYyyy(value));
    setInvalidMsg(null);
  }, [value]);

  const handleTextChange = (raw: string) => {
    const masked = maskDigitsToDdMmYyyy(raw);
    setDisplayText(masked);

    if (masked === "") {
      setInvalidMsg(null);
      onChange("");
      return;
    }

    if (masked.length === 10) {
      const parsed = parseDdMmYyyyToIso(masked);
      if (parsed) {
        setInvalidMsg(null);
        onChange(parsed);
      } else {
        setInvalidMsg("Enter a valid date (DD-MM-YYYY).");
        onChange("");
      }
    } else {
      setInvalidMsg(null);
    }
  };

  const handleBlur = () => {
    if (displayText.trim() === "") {
      setInvalidMsg(null);
      return;
    }
    const parsed = parseDdMmYyyyToIso(displayText);
    if (!parsed) {
      setInvalidMsg("Use DD-MM-YYYY format (e.g., 19-12-2026).");
    } else {
      setInvalidMsg(null);
      setDisplayText(isoToDdMmYyyy(parsed));
      if (parsed !== value) {
        onChange(parsed);
      }
    }
  };

  const openNativePicker = () => {
    if (disabled) return;
    const picker = nativePickerRef.current;
    if (!picker) return;
    try {
      if (typeof picker.showPicker === "function") {
        picker.showPicker();
      } else {
        picker.click();
      }
    } catch {
      picker.focus();
      picker.click();
    }
  };

  return (
    <div className={`space-y-1.5 ${className}`}>
      {label && (
        <label
          htmlFor={inputId}
          className="block text-sm font-medium text-[var(--text-primary)]"
        >
          {label}
        </label>
      )}
      <div className="relative flex items-center">
        <input
          id={inputId}
          type="text"
          inputMode="numeric"
          placeholder="DD-MM-YYYY"
          aria-label={ariaLabel ?? label ?? "Date (DD-MM-YYYY)"}
          aria-invalid={invalidMsg ? true : undefined}
          maxLength={10}
          required={required}
          disabled={disabled}
          value={displayText}
          onChange={(e) => handleTextChange(e.target.value)}
          onBlur={handleBlur}
          className={`w-full rounded-md border bg-[var(--bg-surface)] py-2 pl-3 pr-9 text-sm text-[var(--text-primary)] placeholder:text-[var(--text-secondary)]/70 focus:outline-none focus:ring-2 focus:ring-[var(--brand-tint)] disabled:opacity-60 ${
            invalidMsg
              ? "border-[var(--status-danger)] focus:border-[var(--status-danger)]"
              : "border-[var(--border-default)] focus:border-[var(--brand-primary)]"
          }`}
        />
        <button
          type="button"
          onClick={openNativePicker}
          disabled={disabled}
          aria-label={`Open calendar for ${label ?? ariaLabel ?? "date"}`}
          className="absolute right-2 rounded p-1 text-[var(--text-secondary)] hover:bg-[var(--bg-hover)] hover:text-[var(--text-primary)] cursor-pointer disabled:opacity-50"
        >
          <Calendar className="h-4 w-4" aria-hidden="true" />
        </button>
        <input
          ref={nativePickerRef}
          type="date"
          tabIndex={-1}
          aria-hidden="true"
          value={value}
          disabled={disabled}
          onChange={(e) => {
            const iso = e.target.value;
            setDisplayText(isoToDdMmYyyy(iso));
            setInvalidMsg(null);
            onChange(iso);
          }}
          className="pointer-events-none absolute right-2 h-0 w-0 opacity-0"
        />
      </div>
      {invalidMsg ? (
        <p className="text-xs text-[var(--status-danger)]">{invalidMsg}</p>
      ) : hint ? (
        <p className="text-xs text-[var(--text-secondary)]">{hint}</p>
      ) : null}
    </div>
  );
}
