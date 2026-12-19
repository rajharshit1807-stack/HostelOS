param(
    [ValidateSet("all", "build", "console", "api", "tests", "test")]
    [string]$Action = "all"
)

$ErrorActionPreference = "Stop"
$RepoRoot = $PSScriptRoot
Push-Location $RepoRoot

try {
    # Locate g++ (prefer PATH; fall back to standard MSYS2 UCRT64 install if present)
    if (-not (Get-Command g++ -ErrorAction SilentlyContinue)) {
        $msysBin = Join-Path $env:SystemDrive "msys64\ucrt64\bin"
        if (Test-Path $msysBin) {
            $env:PATH = "$msysBin;" + $env:PATH
        }
    }
    if (-not (Get-Command g++ -ErrorAction SilentlyContinue)) {
        Write-Error "g++ not found. Install MSYS2 UCRT64 g++ (with OpenSSL libcrypto and standalone Asio) and add it to PATH."
        exit 1
    }

    function Invoke-Gpp {
        param([string]$Label, [string[]]$GppArgs)
        Write-Host "Building $Label..."
        & g++ @GppArgs
        if ($LASTEXITCODE -ne 0) {
            Write-Error "Build failed for $Label (exit code $LASTEXITCODE)."
            exit $LASTEXITCODE
        }
    }

    $CommonFlags = @("-std=c++17", "-Wall", "-Wextra", "-I", "backend")
    $ApiFlags = @("-std=c++17", "-Wall", "-Wextra", "-DASIO_STANDALONE", "-D_WIN32_WINNT=0x0A00", "-I", "backend", "-isystem", "backend/third_party/crow")

    $CoreSources = @(
        "backend/security/PasswordHasher.cpp",
        "backend/storage/CsvUtils.cpp",
        "backend/storage/ComplaintRepository.cpp",
        "backend/storage/RoomRepository.cpp",
        "backend/storage/LeaveRepository.cpp",
        "backend/storage/MessRepository.cpp",
        "backend/storage/RouteRepository.cpp",
        "backend/storage/UserRepository.cpp",
        "backend/managers/ComplaintManager.cpp",
        "backend/managers/RoomManager.cpp",
        "backend/managers/LeaveManager.cpp",
        "backend/managers/MessManager.cpp",
        "backend/managers/RouteManager.cpp",
        "backend/managers/AuthManager.cpp",
        "backend/managers/AnalyticsManager.cpp",
        "backend/managers/HostelBackend.cpp"
    )
    $ApiSources = $CoreSources + @(
        "backend/api/ApiHelpers.cpp",
        "backend/api/AuthMiddleware.cpp",
        "backend/api/ApiRoutes.cpp"
    )

    if ($Action -in @("all", "build", "console")) {
        Invoke-Gpp "backend/hostelos.exe" ($CommonFlags + $CoreSources + @("backend/main.cpp", "-lcrypto", "-o", "backend/hostelos.exe"))
    }

    if ($Action -in @("all", "build", "api")) {
        if (-not (Test-Path "backend/third_party/crow/crow_all.h")) {
            Write-Error "Missing backend/third_party/crow/crow_all.h. Follow Crow setup instructions in README.md."
            exit 1
        }
        Invoke-Gpp "backend/hostelos_api.exe" ($ApiFlags + $ApiSources + @("backend/api_server.cpp", "-lcrypto", "-lws2_32", "-lmswsock", "-o", "backend/hostelos_api.exe"))
    }

    if ($Action -in @("all", "build", "tests")) {
        Invoke-Gpp "test_foundation.exe" ($CommonFlags + @("backend/tests/test_foundation.cpp", "-o", "backend/tests/test_foundation.exe"))
        Invoke-Gpp "test_dsa.exe" ($CommonFlags + @("backend/tests/test_dsa.cpp", "-o", "backend/tests/test_dsa.exe"))
        Invoke-Gpp "test_csv_storage.exe" ($CommonFlags + @("backend/storage/CsvUtils.cpp", "backend/storage/ComplaintRepository.cpp", "backend/storage/RoomRepository.cpp", "backend/tests/test_csv_storage.cpp", "-o", "backend/tests/test_csv_storage.exe"))
        Invoke-Gpp "test_complaint_manager.exe" ($CommonFlags + @("backend/storage/CsvUtils.cpp", "backend/storage/ComplaintRepository.cpp", "backend/managers/ComplaintManager.cpp", "backend/tests/test_complaint_manager.cpp", "-o", "backend/tests/test_complaint_manager.exe"))
        Invoke-Gpp "test_room_management.exe" ($CommonFlags + @("backend/storage/CsvUtils.cpp", "backend/storage/ComplaintRepository.cpp", "backend/storage/RoomRepository.cpp", "backend/managers/ComplaintManager.cpp", "backend/managers/RoomManager.cpp", "backend/tests/test_room_management.cpp", "-o", "backend/tests/test_room_management.exe"))
        Invoke-Gpp "test_leave_management.exe" ($CommonFlags + @("backend/storage/CsvUtils.cpp", "backend/storage/ComplaintRepository.cpp", "backend/storage/RoomRepository.cpp", "backend/storage/LeaveRepository.cpp", "backend/storage/MessRepository.cpp", "backend/managers/ComplaintManager.cpp", "backend/managers/RoomManager.cpp", "backend/managers/LeaveManager.cpp", "backend/managers/MessManager.cpp", "backend/tests/test_leave_management.cpp", "-o", "backend/tests/test_leave_management.exe"))
        Invoke-Gpp "test_mess_management.exe" ($CommonFlags + @("backend/storage/CsvUtils.cpp", "backend/storage/ComplaintRepository.cpp", "backend/storage/RoomRepository.cpp", "backend/storage/LeaveRepository.cpp", "backend/storage/MessRepository.cpp", "backend/managers/ComplaintManager.cpp", "backend/managers/RoomManager.cpp", "backend/managers/LeaveManager.cpp", "backend/managers/MessManager.cpp", "backend/tests/test_mess_management.cpp", "-o", "backend/tests/test_mess_management.exe"))
        Invoke-Gpp "test_route_management.exe" ($CommonFlags + @("backend/storage/CsvUtils.cpp", "backend/storage/RoomRepository.cpp", "backend/storage/RouteRepository.cpp", "backend/managers/RoomManager.cpp", "backend/managers/RouteManager.cpp", "backend/tests/test_route_management.cpp", "-o", "backend/tests/test_route_management.exe"))
        Invoke-Gpp "test_auth_management.exe" ($CommonFlags + @("backend/security/PasswordHasher.cpp", "backend/storage/CsvUtils.cpp", "backend/storage/RoomRepository.cpp", "backend/storage/RouteRepository.cpp", "backend/storage/LeaveRepository.cpp", "backend/storage/MessRepository.cpp", "backend/storage/UserRepository.cpp", "backend/managers/RoomManager.cpp", "backend/managers/RouteManager.cpp", "backend/managers/LeaveManager.cpp", "backend/managers/MessManager.cpp", "backend/managers/AuthManager.cpp", "backend/tests/test_auth_management.cpp", "-lcrypto", "-o", "backend/tests/test_auth_management.exe"))
        Invoke-Gpp "test_analytics_integration.exe" ($CommonFlags + $CoreSources + @("backend/tests/test_analytics_integration.cpp", "-lcrypto", "-o", "backend/tests/test_analytics_integration.exe"))
        Invoke-Gpp "test_api_server.exe" ($ApiFlags + $ApiSources + @("backend/tests/test_api_server.cpp", "-lcrypto", "-lws2_32", "-lmswsock", "-o", "backend/tests/test_api_server.exe"))
    }

    if ($Action -in @("all", "test")) {
        $Suites = @(
            "test_foundation.exe",
            "test_dsa.exe",
            "test_csv_storage.exe",
            "test_complaint_manager.exe",
            "test_room_management.exe",
            "test_leave_management.exe",
            "test_mess_management.exe",
            "test_route_management.exe",
            "test_auth_management.exe",
            "test_analytics_integration.exe",
            "test_api_server.exe"
        )
        foreach ($suite in $Suites) {
            $exe = Join-Path "backend/tests" $suite
            if (-not (Test-Path $exe)) {
                Write-Error "Missing test binary: $exe. Run .\build.ps1 -Action tests first."
                exit 1
            }
            Write-Host "=== RUN $suite ==="
            & $exe
            if ($LASTEXITCODE -ne 0) {
                Write-Error "Test suite failed: $suite (exit code $LASTEXITCODE)."
                exit $LASTEXITCODE
            }
        }
        Write-Host "ALL 11 BACKEND TEST SUITES PASSED"
    }
} finally {
    Pop-Location
}
