# Host unit tests for the pure-C jiga modules (not part of the firmware build).
#
# Needs a host C compiler. None ships with ESP-IDF here (esp-clang targets
# riscv32), so this uses `zig cc` from the ziglang pip package, installed once
# outside the repo:
#   C:\Espressif\python_env\idf5.4_py3.12_env\Scripts\python.exe -m pip install --target C:\Espressif\host_test_zig ziglang
# Override the locations with $env:JIGA_TEST_PY / $env:JIGA_TEST_ZIG_DIR.
#
# Usage: .\tests\run_host_tests.ps1

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$py = if ($env:JIGA_TEST_PY) { $env:JIGA_TEST_PY } else { 'C:\Espressif\python_env\idf5.4_py3.12_env\Scripts\python.exe' }
$zig = if ($env:JIGA_TEST_ZIG_DIR) { $env:JIGA_TEST_ZIG_DIR } else { 'C:\Espressif\host_test_zig' }
$out = Join-Path $root 'build\host_tests'
New-Item -ItemType Directory -Force $out | Out-Null

$env:PYTHONPATH = $zig
$srcs = @('tests\test_jiga.c', 'main\jiga_wire.c', 'main\jiga_run.c', 'main\jiga_pop.c', 'main\jiga_triflex.c', 'main\jiga_models.c') | ForEach-Object { Join-Path $root $_ }
$fail = 0
foreach ($check in 0, 1)
{
    $exe = Join-Path $out "test_jiga_check$check.exe"
    & $py -m ziglang cc -std=c11 -Wall -Wextra -Werror "-DJIGA_PRODUTO_CHECK_ENABLED=$check" -I (Join-Path $root 'main') $srcs -o $exe
    if ($LASTEXITCODE -ne 0) { Write-Host 'compile failed'; exit 1 }
    Write-Host "JIGA_PRODUTO_CHECK_ENABLED=$check"
    & $exe
    if ($LASTEXITCODE -ne 0) { $fail = 1 }
}

# Pure Ethernet addressing modules: one suite each, same flags.
$pairs = @(
    @{ Name = 'test_eth_netcfg'; Srcs = @('tests\test_eth_netcfg.c', 'main\eth_netcfg.c') },
    @{ Name = 'test_ip_editor'; Srcs = @('tests\test_ip_editor.c', 'main\ip_editor.c') }
)
foreach ($p in $pairs)
{
    $exe = Join-Path $out "$($p.Name).exe"
    $psrcs = $p.Srcs | ForEach-Object { Join-Path $root $_ }
    & $py -m ziglang cc -std=c11 -Wall -Wextra -Werror -I (Join-Path $root 'main') $psrcs -o $exe
    if ($LASTEXITCODE -ne 0) { Write-Host 'compile failed'; exit 1 }
    Write-Host $p.Name
    & $exe
    if ($LASTEXITCODE -ne 0) { $fail = 1 }
}
exit $fail
