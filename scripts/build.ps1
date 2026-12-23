param(
    [ValidateSet("local-release", "local-debug", "windows-release", "windows-debug")]
    [string]$Preset = "local-release",
    [switch]$SkipTests,
    [switch]$ConfigureOnly
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot

function Find-VisualStudioRoot {
    $candidates = @(
        "C:\Program Files\Microsoft Visual Studio\18\Community",
        "C:\Program Files\Microsoft Visual Studio\18\Professional",
        "C:\Program Files\Microsoft Visual Studio\18\Enterprise",
        "C:\Program Files\Microsoft Visual Studio\18\BuildTools",
        "C:\Program Files\Microsoft Visual Studio\2022\Community",
        "C:\Program Files\Microsoft Visual Studio\2022\Professional",
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise",
        "C:\Program Files\Microsoft Visual Studio\2022\BuildTools"
    )
    foreach ($dir in $candidates) {
        if (Test-Path (Join-Path $dir "VC\Auxiliary\Build\vcvars64.bat")) {
            return $dir
        }
    }
    throw "Visual Studio with C++ toolchain (vcvars64.bat) was not found."
}

$vsRoot = Find-VisualStudioRoot
$vcvars = Join-Path $vsRoot "VC\Auxiliary\Build\vcvars64.bat"
$cmakeDir = Join-Path $vsRoot "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
$ninjaDir = Join-Path $vsRoot "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"

Write-Host "[OpenPickup] Using Visual Studio at: $vsRoot"

# Import MSVC x64 developer environment into current PowerShell session
$envDump = cmd.exe /s /c "`"$vcvars`" >nul && set"
if ($LASTEXITCODE -ne 0) {
    throw "Failed to initialize MSVC environment via vcvars64.bat."
}
foreach ($line in $envDump) {
    $idx = $line.IndexOf('=')
    if ($idx -gt 0) {
        $name = $line.Substring(0, $idx)
        $value = $line.Substring($idx + 1)
        [Environment]::SetEnvironmentVariable($name, $value, "Process")
    }
}

$extraPaths = @()
if (Test-Path $cmakeDir) { $extraPaths += $cmakeDir }
if (Test-Path $ninjaDir) { $extraPaths += $ninjaDir }
if ($extraPaths.Count -gt 0) {
    $env:PATH = ($extraPaths -join ";") + ";" + $env:PATH
}

Push-Location $repoRoot
try {
    Write-Host "[OpenPickup] Configuring preset '$Preset'..."
    & cmake --preset $Preset
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    if ($ConfigureOnly) {
        exit 0
    }

    Write-Host "[OpenPickup] Building preset '$Preset'..."
    & cmake --build --preset $Preset
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    if (-not $SkipTests) {
        Write-Host "[OpenPickup] Running CTest for preset '$Preset'..."
        & ctest --preset $Preset --output-on-failure
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
}
finally {
    Pop-Location
}
