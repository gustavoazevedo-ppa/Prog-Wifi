# format.ps1 - Format or check the project C sources with clang-format and the root .clang-format.
#
# USAGE:
#   .\scripts\format.ps1             # format main/ and tests/ in place
#   .\scripts\format.ps1 -Check      # report unformatted files, exit 1 if any (changes nothing)
#   .\scripts\format.ps1 -Check -Staged   # same, only the C files staged for commit (pre-commit hook)
#
# Scope: tracked *.c / *.h under main/ and tests/. The vendored components/enc28j60/ and
# managed_components/ are never touched.
#
# The formatter is pinned to the esp-clang 18 clang-format shipped with the ESP-IDF tools, the
# same engine as the clangd set in .vscode/settings.json. Other versions can format differently.
# Set CLANG_FORMAT to use another binary.
param(
    [switch]$Check,
    [switch]$Staged
)

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot  = Split-Path -Parent $scriptDir

$clangFormat = $env:CLANG_FORMAT
if (-not $clangFormat) {
    $clangFormat = "C:\Espressif\tools\esp-clang\esp-18.1.2_20240912\esp-clang\bin\clang-format.exe"
}
if (-not (Test-Path $clangFormat)) {
    Write-Error "clang-format not found at $clangFormat (set CLANG_FORMAT to its path)."
    exit 2
}

Push-Location $repoRoot
try {
    $patterns = @('main/*.c', 'main/*.h', 'tests/*.c', 'tests/*.h')
    if ($Staged) {
        # Added, copied, modified or renamed files only (a deleted file has nothing to check)
        $files = @(git diff --cached --name-only --diff-filter=ACMR -- $patterns)
    } else {
        $files = @(git ls-files -- $patterns)
    }
    if ($files.Count -eq 0) {
        exit 0
    }

    if ($Check) {
        $bad = @()
        foreach ($f in $files) {
            & $clangFormat --dry-run --Werror --style=file $f 2>$null
            if ($LASTEXITCODE -ne 0) {
                $bad += $f
            }
        }
        if ($bad.Count -gt 0) {
            Write-Host "Not formatted with .clang-format:"
            $bad | ForEach-Object { Write-Host "  $_" }
            Write-Host "Run .\scripts\format.ps1 to fix, then stage the files again."
            exit 1
        }
        exit 0
    }

    & $clangFormat -i --style=file $files
    exit $LASTEXITCODE
} finally {
    Pop-Location
}
