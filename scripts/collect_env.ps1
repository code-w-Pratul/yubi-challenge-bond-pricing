# Collects the benchmark environment by RUNNING commands (nothing is hard-coded or guessed).
# Windows / PowerShell only. Usage: scripts/collect_env.ps1 -BuildDir build/bench -Out build/bench/env.json
param(
  [string]$BuildDir = "build/bench",
  [string]$Out = "build/bench/env.json"
)
$ErrorActionPreference = "Stop"

function Cache($name) {
  $line = Select-String -Path (Join-Path $BuildDir "CMakeCache.txt") -Pattern "^$name`:[A-Z]+=(.*)$" | Select-Object -First 1
  if ($line) { return $line.Matches[0].Groups[1].Value } else { return $null }
}

$cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
$cpuCount = (Get-CimInstance Win32_Processor | Measure-Object).Count
$cs = Get-CimInstance Win32_ComputerSystem
$os = Get-CimInstance Win32_OperatingSystem
$mem = Get-CimInstance Win32_PhysicalMemory
$compiler = Cache "CMAKE_CXX_COMPILER"
$compilerVersion = (& $compiler --version 2>&1 | Select-Object -First 1)
$compilerTarget = (& $compiler -dumpmachine 2>&1 | Select-Object -First 1)
$cmakeVersion = (& cmake --version 2>&1 | Select-Object -First 1)
$ninjaVersion = (& ninja --version 2>&1 | Select-Object -First 1)
$power = (& powercfg /getactivescheme 2>&1 | Select-Object -First 1)

$cc = Get-Content (Join-Path $BuildDir "compile_commands.json") -Raw | ConvertFrom-Json
$benchCmd = ($cc | Where-Object { $_.file -like "*bench_pricing.cpp" } | Select-Object -First 1).command
$libCmd = ($cc | Where-Object { $_.file -like "*src/pricing/pricing.cpp" } | Select-Object -First 1).command

$bench = Get-ChildItem $BuildDir -Filter yubi_bench.exe -Recurse | Select-Object -First 1
$hash = (Get-FileHash $bench.FullName -Algorithm SHA256).Hash

$info = [ordered]@{
  collected_at         = (Get-Date).ToString("o")
  commands             = [ordered]@{
    cpu     = "Get-CimInstance Win32_Processor"
    ram     = "Get-CimInstance Win32_ComputerSystem; Get-CimInstance Win32_PhysicalMemory"
    os      = "Get-CimInstance Win32_OperatingSystem"
    power   = "powercfg /getactivescheme"
    compiler = "<CMAKE_CXX_COMPILER> --version ; <CMAKE_CXX_COMPILER> -dumpmachine"
    flags   = "CMakeCache.txt and compile_commands.json of the benchmark build"
  }
  cpu_model            = $cpu.Name.Trim()
  cpu_manufacturer     = $cpu.Manufacturer
  cpu_sockets          = $cpuCount
  cpu_physical_cores   = ($cpu.NumberOfCores * $cpuCount)
  cpu_logical_cores    = ($cpu.NumberOfLogicalProcessors * $cpuCount)
  cpu_max_clock_mhz    = $cpu.MaxClockSpeed
  cpu_current_clock_mhz = $cpu.CurrentClockSpeed
  cpu_l2_cache_kb      = $cpu.L2CacheSize
  cpu_l3_cache_kb      = $cpu.L3CacheSize
  ram_total_bytes      = [int64]$cs.TotalPhysicalMemory
  ram_modules          = @($mem | ForEach-Object { [ordered]@{ capacity_bytes = [int64]$_.Capacity; speed_mhz = $_.Speed; configured_clock_mhz = $_.ConfiguredClockSpeed } })
  os_caption           = $os.Caption
  os_version           = $os.Version
  os_build             = $os.BuildNumber
  os_architecture      = $os.OSArchitecture
  power_plan           = $power
  compiler_path        = $compiler
  compiler_version     = $compilerVersion
  compiler_target      = $compilerTarget
  cmake_version        = $cmakeVersion
  ninja_version        = $ninjaVersion
  cmake_build_type     = (Cache "CMAKE_BUILD_TYPE")
  cmake_cxx_flags      = (Cache "CMAKE_CXX_FLAGS")
  cmake_cxx_flags_release = (Cache "CMAKE_CXX_FLAGS_RELEASE")
  compile_command_bench_pricing_cpp = $benchCmd
  compile_command_src_pricing_cpp   = $libCmd
  benchmark_binary     = $bench.FullName
  benchmark_binary_sha256 = $hash
  benchmark_binary_bytes = $bench.Length
}
$info | ConvertTo-Json -Depth 5 | Set-Content -Path $Out -Encoding utf8
Write-Output "wrote $Out"
