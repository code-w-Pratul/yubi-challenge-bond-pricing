# Runs the four benchmark workloads and writes docs/benchmark-results.md from the raw output.
# Windows / PowerShell. Prerequisite: cmake --preset bench ; cmake --build --preset bench
#   (needs cmake, ninja, the compiler's runtime DLL directory and python3 on PATH)
# Usage: scripts/run_benchmarks.ps1
$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")

$buildDir = "build/bench"
$exe = (Get-ChildItem $buildDir -Filter yubi_bench.exe -Recurse | Select-Object -First 1).FullName
$resultsJson = "$buildDir/results.json"
$envJson = "$buildDir/env.json"
$stderrLog = "$buildDir/benchmark.stderr.txt"

# Parameters are recorded literally in the report.
$benchArgs = @(
  "--benchmark_repetitions=10",
  "--benchmark_min_warmup_time=0.5",
  "--benchmark_min_time=1.0s",
  "--benchmark_out=$resultsJson",
  "--benchmark_out_format=json"
)

& (Join-Path $PSScriptRoot "collect_env.ps1") -BuildDir $buildDir -Out $envJson
$cmdline = "yubi_bench.exe " + ($benchArgs -join " ")
Write-Output "running: $cmdline"
# Start-Process keeps stderr (the library prints its warnings there) from becoming a PowerShell error.
$proc = Start-Process -FilePath $exe -ArgumentList $benchArgs -NoNewWindow -Wait -PassThru `
  -RedirectStandardOutput "$buildDir/benchmark.stdout.txt" -RedirectStandardError $stderrLog
if ($proc.ExitCode -ne 0) { throw "benchmark exited with code $($proc.ExitCode)" }

# Keep the raw data next to the report.
Copy-Item $resultsJson docs/benchmark-results.json -Force
Copy-Item $envJson docs/benchmark-env.json -Force
Copy-Item "$buildDir/benchmark.stdout.txt" docs/benchmark-console-output.txt -Force
Copy-Item $stderrLog docs/benchmark-stderr.txt -Force
Set-Content -Path docs/benchmark-command.txt -Value $cmdline -Encoding ascii
python scripts/make_benchmark_report.py docs/benchmark-results.json docs/benchmark-env.json docs/benchmark-command.txt docs/benchmark-stderr.txt docs/benchmark-results.md
