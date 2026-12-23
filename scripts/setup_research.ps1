param(
    [string]$VenvDir = "C:\Dev\OpenPickupCache\venv",
    [string]$PythonVersion = "3.12",
    [string]$TorchIndexUrl = "https://download.pytorch.org/whl/cu126",
    [switch]$CpuOnly
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$reqFile = Join-Path $repoRoot "research\requirements.txt"

if (-not (Get-Command uv -ErrorAction SilentlyContinue)) {
    throw "'uv' was not found on PATH. Install uv or create a Python 3.12 venv manually."
}

$venvParent = Split-Path -Parent $VenvDir
if (-not (Test-Path $venvParent)) {
    New-Item -ItemType Directory -Path $venvParent -Force | Out-Null
}

Write-Host "[OpenPickup] Creating Python $PythonVersion virtual environment at: $VenvDir"
& uv venv $VenvDir --python $PythonVersion --allow-existing
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$venvPython = Join-Path $VenvDir "Scripts\python.exe"

if ($CpuOnly) {
    Write-Host "[OpenPickup] Installing PyTorch (CPU)..."
    & uv pip install --python $venvPython torch
}
else {
    Write-Host "[OpenPickup] Installing PyTorch (CUDA wheel from $TorchIndexUrl)..."
    & uv pip install --python $venvPython torch --index-url $TorchIndexUrl
}
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "[OpenPickup] Installing DSP and research dependencies from $reqFile..."
& uv pip install --python $venvPython -r $reqFile
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "[OpenPickup] Verifying research environment..."
& $venvPython -c "import torch, numpy, scipy, soundfile, librosa, auraloss, requests, tqdm; loss = auraloss.freq.MultiResolutionSTFTLoss(); print('Python:', __import__('sys').version.split()[0]); print('Torch:', torch.__version__, '| CUDA available:', torch.cuda.is_available(), '| Device:', torch.cuda.get_device_name(0) if torch.cuda.is_available() else 'CPU'); print('SciPy:', scipy.__version__, '| Librosa:', librosa.__version__, '| auraloss MRSTFT OK')"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
