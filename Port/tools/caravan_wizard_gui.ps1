# Caravan build wizard, graphical, on Windows: loads the compiler environment,
# then starts caravan_wizard_gui.py, which opens the page in your browser.
#
# Usage (from anywhere; the script finds the repository itself):
#   powershell -ExecutionPolicy Bypass -File Port\tools\caravan_wizard_gui.ps1
#   powershell -ExecutionPolicy Bypass -File Port\tools\caravan_wizard_gui.ps1 -Load import\my-server.json
#   pwsh Port\tools\caravan_wizard_gui.ps1 -NoBrowser -Port 8765
#
#   -Load FILE   start from a selection JSON (caravan_wizard.py --save); a backup
#                zip is restored on the page instead (Restore backup...)
#   -Port N      port on 127.0.0.1 (default: any free one)
#   -NoBrowser   print the address instead of opening it
#   -NoVsDev     do not load Visual Studio's environment (the page still
#                edits settings files and backups; its Build then fails)
# Anything else is passed to caravan_wizard_gui.py as it is.
#
# Why a script: the page's Build runs CMake, and CMake finds cl / clang-cl
# only in a terminal with Visual Studio's x64 environment loaded (docs/README.md,
# "Windows prerequisites"). This loads it the way that section's vsdev
# function does, unless the terminal has it already.
#
# Kept to ASCII and to what Windows PowerShell 5.1 understands (no ?? or ?:),
# as that is the PowerShell every Windows has.

param(
    [string]$Load,
    [int]$Port = 0,
    [switch]$NoBrowser,
    [switch]$NoVsDev,
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Rest
)
$ErrorActionPreference = 'Stop'

# <repo>\Port\tools\<this>
$Repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$Wizard = Join-Path $PSScriptRoot 'caravan_wizard_gui.py'

function Test-Command([string]$Name) {
    return [bool](Get-Command $Name -ErrorAction SilentlyContinue)
}

# --- Visual Studio's x64 environment ------------------------------------------------------------

function Enter-VsDev {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) {
        Write-Warning "Visual Studio was not found ($vswhere). The page works, but Build needs Visual Studio 2022 with the C++ workload (docs/README.md, 'Windows prerequisites')."
        return
    }
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) {
        Write-Warning 'Visual Studio has no C++ x64 tools (the "Desktop development with C++" workload); Build will fail.'
        return
    }
    $env:PATH = "$(Split-Path $vswhere);$env:PATH"   # VsDevCmd calls vswhere by name
    $here = Get-Location
    Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
    Set-Location $here
    Write-Host "Loaded the compiler environment of $vs"
}

if ($NoVsDev) {
    Write-Host 'Not loading Visual Studio (-NoVsDev): Build will fail unless this terminal has the compiler environment.'
} elseif ((Test-Command 'cl') -or (Test-Command 'clang-cl')) {
    Write-Host 'The compiler environment is already loaded.'
} else {
    Enter-VsDev
}

# --- Python ------------------------------------------------------------------------------------
#
# The py launcher first (python.org installs it), then python on PATH. The
# python.exe in WindowsApps is the Microsoft Store's stub, which opens the
# Store instead of running anything, so it does not count.

function Find-Python {
    # A missing interpreter writes to stderr, which Windows PowerShell 5.1 turns
    # into a terminating error under 'Stop': probe with 'Continue'.
    $ErrorActionPreference = 'Continue'
    $candidates = @()
    if (Test-Command 'py') { $candidates += ,@('py', '-3') }
    foreach ($name in @('python', 'python3')) {
        $found = Get-Command $name -ErrorAction SilentlyContinue
        if ($found -and $found.Source -notlike '*\WindowsApps\*') { $candidates += ,@($found.Source) }
    }
    foreach ($candidate in $candidates) {
        $exe = $candidate[0]
        $pre = @($candidate | Select-Object -Skip 1)
        # The GUI needs 3.9 (Path.is_relative_to, str.removeprefix); 3.11 adds the TOML check.
        try {
            & $exe @pre -c 'import sys; sys.exit(0 if sys.version_info >= (3, 9) else 1)' 2>$null
            if ($LASTEXITCODE -eq 0) { return , $candidate }
        } catch { }
    }
    return $null
}

$python = Find-Python
if (-not $python) {
    Write-Error 'Python 3.9 or newer was not found. Install it from python.org (with the py launcher), or: winget install Python.Python.3.12'
    exit 2
}
$pyExe = $python[0]
$pyPre = @($python | Select-Object -Skip 1)

# --- run ---------------------------------------------------------------------------------------

$wizardArgs = @()
if ($Load) { $wizardArgs += @('--load', (Resolve-Path $Load).Path) }   # resolved here: the wizard runs from the repository
if ($Port -gt 0) { $wizardArgs += @('--port', "$Port") }
if ($NoBrowser) { $wizardArgs += '--no-browser' }
if ($Rest) { $wizardArgs += $Rest }

Set-Location $Repo
& $pyExe @pyPre $Wizard @wizardArgs
exit $LASTEXITCODE
