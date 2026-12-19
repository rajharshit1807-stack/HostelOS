import type { ApiErrorEnvelope } from "../types/api";

export class ApiError extends Error {
  public readonly status: number;
  public readonly code: string;
  public readonly isNetworkError: boolean;

  constructor(status: number, code: string, message: string, isNetworkError = false) {
    super(message);
    this.name = "ApiError";
    this.status = status;
    this.code = code;
    this.isNetworkError = isNetworkError;
  }
}

let inMemoryCsrfToken = "";
let unauthorizedHandler: (() => void) | null = null;

export function setMemoryCsrfToken(token: string): void {
  inMemoryCsrfToken = token;
}

export function setUnauthorizedHandler(handler: (() => void) | null): void {
  unauthorizedHandler = handler;
}

export function readCsrfCookie(): string {
  if (typeof document === "undefined") {
    return "";
  }
  const parts = document.cookie.split("; ");
  for (const part of parts) {
    if (part.startsWith("hostelos_csrf=")) {
      return decodeURIComponent(part.slice("hostelos_csrf=".length));
    }
  }
  return "";
}

function getEffectiveCsrfToken(): string {
  return readCsrfCookie() || inMemoryCsrfToken;
}

export interface ApiRequestOptions {
  method?: "GET" | "POST" | "PUT" | "PATCH" | "DELETE";
  body?: unknown;
  skipAuthRedirect?: boolean;
  skipCsrf?: boolean;
  headers?: Record<string, string>;
}

export async function apiFetch<T>(path: string, options: ApiRequestOptions = {}): Promise<T> {
  const method = (options.method ?? "GET").toUpperCase();
  const headers: Record<string, string> = {
    Accept: "application/json",
    ...(options.headers ?? {}),
  };

  let serializedBody: string | undefined;
  if (options.body !== undefined) {
    headers["Content-Type"] = "application/json";
    serializedBody =
      typeof options.body === "string" ? options.body : JSON.stringify(options.body);
  }

  const isStateChanging = !["GET", "HEAD", "OPTIONS"].includes(method);
  if (isStateChanging && !options.skipCsrf) {
    const csrf = getEffectiveCsrfToken();
    if (csrf) {
      headers["X-CSRF-Token"] = csrf;
    }
  }

  let response: Response;
  try {
    response = await fetch(path, {
      method,
      headers,
      credentials: "include",
      body: serializedBody,
    });
  } catch (err) {
    if (import.meta.env.DEV) {
      console.debug("[HostelOS API] Network request failed:", method, path, err);
    }
    throw new ApiError(
      0,
      "NETWORK_ERROR",
      "Unable to connect to the HostelOS server. Please try again.",
      true
    );
  }

  const contentType = response.headers.get("Content-Type") ?? "";
  if (contentType.includes("text/csv")) {
    const text = await response.text();
    if (!response.ok) {
      throw new ApiError(response.status, "CSV_EXPORT_ERROR", `CSV export failed (${response.status}).`);
    }
    return text as unknown as T;
  }

  let parsed: unknown = null;
  const rawText = await response.text();
  if (rawText.length > 0) {
    try {
      parsed = JSON.parse(rawText) as unknown;
    } catch {
      if (!response.ok) {
        throw new ApiError(
          response.status,
          "INVALID_RESPONSE",
          `Server returned status ${response.status} with non-JSON response.`
        );
      }
      throw new ApiError(500, "INVALID_JSON", "Received malformed JSON from server.");
    }
  }

  const envelope = parsed as Partial<ApiErrorEnvelope> | null;
  if (!response.ok || (envelope && envelope.ok === false)) {
    const code = envelope?.code ?? `HTTP_${response.status}`;
    const msg = envelope?.error ?? `Request failed with status ${response.status}.`;
    if (response.status === 401 && !options.skipAuthRedirect) {
      setMemoryCsrfToken("");
      if (unauthorizedHandler) {
        unauthorizedHandler();
      }
    }
    throw new ApiError(response.status, code, msg);
  }

  return parsed as T;
}

export async function apiDownloadCsv(path: string, fallbackFilename: string): Promise<void> {
  const csvContent = await apiFetch<string>(path, { method: "GET" });
  const blob = new Blob([csvContent], { type: "text/csv;charset=utf-8" });
  const url = URL.createObjectURL(blob);
  const anchor = document.createElement("a");
  anchor.href = url;
  anchor.download = fallbackFilename;
  document.body.appendChild(anchor);
  anchor.click();
  document.body.removeChild(anchor);
  URL.revokeObjectURL(url);
}
