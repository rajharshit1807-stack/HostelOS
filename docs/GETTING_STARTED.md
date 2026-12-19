# HostelOS — Getting Started Guide

Follow these steps to set up, build, test, and run **HostelOS v1.0.0** locally on Windows.

---

## 1. Prerequisites

| Tool | Purpose | Notes |
|---|---|---|
| **MSYS2 UCRT64 `g++`** | Compiles C++17 backend & tests | Ensure `g++` is in `PATH` (or installed at standard `C:\msys64\ucrt64\bin`). |
| **OpenSSL 3 (`libcrypto`)** | Argon2id password hashing & CSPRNG tokens | Installed via MSYS2: `mingw-w64-ucrt-x86_64-openssl`. |
| **Standalone Asio** | Required by Crow HTTP server | Installed via MSYS2: `mingw-w64-ucrt-x86_64-asio`. |
| **Crow v1.3.5 (`crow_all.h`)** | Single-header C++ REST API framework | Placed under `backend/third_party/crow/` (gitignored; setup below). |
| **Node.js LTS & npm** | Builds and runs the React + Vite frontend | Tested with Node.js `v26.15.1` LTS / npm `11.21.3`. |
| **Windows PowerShell 5.1+** | Runs `build.ps1` helper and startup commands | Pre-installed on Windows. |

---

## 2. Clone the Repository

```powershell
git clone https://github.com/rajharshit1807-stack/HostelOS.git
cd HostelOS
```

---

## 3. Install Crow Dependency (Once)

Install standalone Asio and OpenSSL in MSYS2 UCRT64 shell if not already present:

```bash
pacman -S mingw-w64-ucrt-x86_64-openssl mingw-w64-ucrt-x86_64-asio
```

Download the official **Crow v1.3.5** release header (`crow_all.h`) and license from `https://github.com/CrowCpp/Crow/releases/tag/v1.3.5` and place them in:

```text
backend/third_party/crow/
  crow_all.h
  LICENSE
```

Verify the SHA-256 checksum matches the official release asset before building.

*(Note: `backend/hostelos.exe` console app builds without Crow or Asio.)*

---

## 4. Build Backend & Run All 11 Automated Tests

Use the automated PowerShell helper from the repository root:

```powershell
# Build console app, Crow REST API, all 11 test binaries, and execute all tests
.\build.ps1 -Action all
```

Individual actions are also available:

```powershell
.\build.ps1 -Action console   # Build backend/hostelos.exe only
.\build.ps1 -Action api       # Build backend/hostelos_api.exe only
.\build.ps1 -Action tests     # Compile all 11 test suites
.\build.ps1 -Action test      # Run all compiled test suites
```

---

## 5. Install Frontend Dependencies

```powershell
cd frontend
npm.cmd install
```

*(In Windows PowerShell with Restricted script execution policy, use `npm.cmd` instead of `npm`.)*

Verify TypeScript types and production build:

```powershell
npm.cmd run verify
```

Return to the repository root when finished (`cd ..`).

---

## 6. First-Time Initial Warden Setup

On a clean installation, HostelOS requires creating the initial **Warden** account locally before student registration or login is permitted. HTTP bootstrap is intentionally disabled.

```powershell
# For default runtime directory (data/):
.\backend\hostelos_api.exe --setup-warden

# Or for an isolated test directory (recommended for manual testing):
.\backend\hostelos_api.exe --data-dir backend/tests/tmp_local_demo --setup-warden
```

Enter a name and a password (minimum 8 characters, not all whitespace; terminal echo is suppressed on interactive consoles). Remember the printed Warden User ID (e.g., `WRD-101`).

---

## 7. Start Both Servers

Open **two separate PowerShell terminals**.

**Terminal 1 — Crow REST API Server** (from repository root):

```powershell
.\backend\hostelos_api.exe --origin http://127.0.0.1:5173 --origin http://localhost:5173
```

*(Add `--data-dir backend/tests/tmp_local_demo` to use an isolated dataset instead of `data/`.)*

**Terminal 2 — Vite React Dev Server** (from `frontend/`):

```powershell
cd frontend
npm.cmd run dev
```

Open **`http://127.0.0.1:5173`** in your browser. Vite proxies `/api` requests automatically to `http://127.0.0.1:8080`.

Optional: Run the console-only backend independently:

```powershell
.\backend\hostelos.exe
```

---

## 8. Common Troubleshooting

| Symptom | Cause | Fix |
|---|---|---|
| `g++ not found` when running `build.ps1` | MSYS2 UCRT64 is not on `PATH` or installed in a custom path | Add your MSYS2 `ucrt64\bin` folder to `PATH` and re-run. |
| `Permission denied` linking `hostelos_api.exe` | Existing server process is still running and locks the `.exe` | Stop the running `hostelos_api.exe` terminal (`Ctrl+C`) before rebuilding. |
| `Missing backend/third_party/crow/crow_all.h` | Crow header not yet downloaded | Follow Section 3 to place `crow_all.h` in `backend/third_party/crow/`. |
| `Unable to connect to the HostelOS server` in browser | `hostelos_api.exe` is not running on port `8080` | Start Terminal 1 first and check `http://127.0.0.1:8080/api/health`. |
| `npm.ps1 cannot be loaded` in PowerShell | Restricted PowerShell execution policy | Use `npm.cmd` (e.g., `npm.cmd run dev`, `npm.cmd run verify`). |
| `Cross-origin request from untrusted origin blocked` (`403`) | Missing `--origin` flag for Vite dev URL | Pass `--origin http://127.0.0.1:5173 --origin http://localhost:5173`. |
| Logged out after restarting `hostelos_api.exe` | Expected behavior (sessions are stored in memory) | Sign in again; all persisted CSV records remain intact. |
| Unresolved `.commit_journal` error on startup | Server stopped mid-write | Restore/inspect backups in `--data-dir` before retrying; do not delete valid CSV files blindly. |
| `Student registration is disabled` | Clean install has not completed local Warden setup | Run `.\backend\hostelos_api.exe --setup-warden` (Section 6). |

---

## 9. Production Deployment Notes

HostelOS defaults to localhost (`127.0.0.1:8080`). For any network deployment:

- Place a TLS reverse proxy (Nginx/Caddy) in front of the API server.
- Bind `hostelos_api` to `--host 127.0.0.1`.
- Enable `--secure-cookies` so cookies include the `Secure` flag over HTTPS.
- Pass exact HTTPS `--origin` allowlist values.
- Configure a **Content-Security-Policy (CSP)** header at the static frontend host or reverse proxy (deferred from v1.0.0 backend scope since the API returns JSON/CSV rather than HTML).
