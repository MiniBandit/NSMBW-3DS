# Windows, step one ("Build NSMBW CIA.bat" runs this first): finds Python and devkitPro
# and, once you agree, installs what is missing: Python with winget, devkitPro with its
# own installer. Writes the Python to use (a full path) to -PythonOut. Leaves with 0 when
# everything is there, else 1 with what to do printed. Windows PowerShell 5.1: no newer syntax.
# From MiniBandit's Mario Kart Wii 3DS builder.
param([string]$PythonOut = 'build\python-path.txt')
$ErrorActionPreference = 'Continue'
$ProgressPreference = 'SilentlyContinue'

function Update-SessionPath {
    $env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')
}

# A 64-bit Python 3.10 to 3.15. The Microsoft Store's placeholder "python" fails the check.
function Find-Python {
    # single quotes only: PowerShell 5.1 passes double quotes on mangled
    $check = 'import sys; print(sys.executable); sys.exit(0 if (3, 10) <= sys.version_info[:2] < (3, 16) and sys.maxsize > 2**32 else 1)'
    $versions = '3.14', '3.13', '3.12', '3.11', '3.15', '3.10'
    $tries = @()
    if (Get-Command py -ErrorAction SilentlyContinue) { foreach ($v in $versions) { $tries += , @('py', "-$v") } }
    if (Get-Command python -ErrorAction SilentlyContinue) { $tries += , @('python') }
    foreach ($v in $versions) {
        $n = 'Python' + $v.Replace('.', '')
        foreach ($folder in @("$env:LOCALAPPDATA\Programs\Python\$n", "$env:ProgramFiles\$n")) {
            if (Test-Path "$folder\python.exe") { $tries += , @("$folder\python.exe") }
        }
    }
    foreach ($try in $tries) {
        $rest = @(); if ($try.Count -gt 1) { $rest = $try[1..($try.Count - 1)] }
        try { $out = & $try[0] @rest -c $check 2>$null } catch { continue }
        if ($LASTEXITCODE -ne 0 -or -not $out) { continue }
        $path = ([string]$out).Trim()
        if (Test-Path -LiteralPath $path) { return $path }
    }
    return $null
}

# devkitPro with its 3DS tools, on any drive (as tools\build_cia.py looks).
function Find-DevkitPro {
    $places = @()
    if ($env:DEVKITPRO_WIN) { $places += $env:DEVKITPRO_WIN }
    foreach ($d in 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J') { $places += "$($d):\devkitPro" }
    foreach ($p in $places) {
        if ((Test-Path "$p\devkitARM") -and (Test-Path "$p\libctru") -and (Test-Path "$p\tools\bin\tex3ds.exe")) { return $p }
    }
    return $null
}

function Install-Python {
    if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
        Write-Host "This Windows has no winget, which installs Python. Get 'App Installer' from the Microsoft Store" -ForegroundColor Yellow
        Write-Host "and start again, or install Python 3.13 yourself: https://www.python.org/downloads/" -ForegroundColor Yellow
        return
    }
    Write-Host "Installing Python 3.13..." -ForegroundColor Cyan
    # Windows on ARM: x64 Python, so its packages match
    $arch = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { @('--architecture', 'x64') } else { @() }
    & winget install --id Python.Python.3.13 --exact --silent --scope user --accept-package-agreements --accept-source-agreements @arch
    # 0: installed; the others: it already was, and nothing newer
    if ($LASTEXITCODE -notin 0, -1978335189, -1978335135) {
        Write-Host "winget could not install Python (code $LASTEXITCODE)." -ForegroundColor Yellow
    }
    Update-SessionPath
}

function Install-DevkitPro {
    $version = '3.0.3'; $size = 196304
    $url = "https://github.com/devkitPro/installer/releases/download/v$version/devkitProUpdater-$version.exe"
    $file = Join-Path $env:TEMP "devkitProUpdater-$version.exe"
    Write-Host "Downloading devkitPro's installer from devkitPro's GitHub page..." -ForegroundColor Cyan
    try {
        [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
        Invoke-WebRequest -Uri $url -OutFile $file -UseBasicParsing
    } catch {
        Write-Host "The download failed: $($_.Exception.Message)" -ForegroundColor Yellow
        return
    }
    if ((Get-Item $file).Length -ne $size) {
        Write-Host "The downloaded installer is not the expected file, so it was not run." -ForegroundColor Yellow
        Remove-Item $file -ErrorAction SilentlyContinue
        return
    }
    Write-Host "devkitPro's installer opens now. Keep its choices, but make sure '3DS Development' is ticked." -ForegroundColor Cyan
    foreach ($d in 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J') {
        if (Test-Path "$($d):\devkitPro") {
            Write-Host "Part of devkitPro is already there: choose to change or update it, and tick '3DS Development'."
            break
        }
    }
    Write-Host "Let it finish and close it; this window then carries on."
    Start-Process -FilePath $file -Wait
    Remove-Item $file -ErrorAction SilentlyContinue
    Update-SessionPath
}

function Get-Missing([string]$python) {
    $missing = @()
    if (-not $python) { $missing += 'Python' }
    if (-not (Find-DevkitPro)) { $missing += 'devkitPro' }
    return , $missing
}

$python = Find-Python
$missing = Get-Missing $python
if ($missing.Count -gt 0) {
    Write-Host "Building the game needs free programs this computer doesn't have yet: $($missing -join ', ')." -ForegroundColor Cyan
    Write-Host "They can be installed for you now. Windows may ask for permission: choose Yes."
    Read-Host "Press Enter to install them, or close this window to stop" | Out-Null
    if ($missing -contains 'Python') { Install-Python }
    if ($missing -contains 'devkitPro') { Install-DevkitPro }
    $python = Find-Python
    $missing = Get-Missing $python
}
if ($missing.Count -gt 0) {
    Write-Host "Still missing: $($missing -join ', '). Close this window and start the builder again." -ForegroundColor Yellow
    if ($missing -contains 'devkitPro') {
        Write-Host "devkitPro: https://github.com/devkitPro/installer/releases (tick '3DS Development')."
        Write-Host "If it is not in a folder named devkitPro at the top of a drive, set DEVKITPRO_WIN to its folder."
    }
    exit 1
}
# in this console's code page, for "set /p" in the .bat
$folder = Split-Path $PythonOut
if ($folder) { New-Item -ItemType Directory -Force -Path $folder | Out-Null }
[IO.File]::WriteAllText((Join-Path (Get-Location).Path $PythonOut), $python, [Text.Encoding]::GetEncoding([Console]::OutputEncoding.CodePage))
exit 0
