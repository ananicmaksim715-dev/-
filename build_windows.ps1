param([string]$QtDir = $env:QT_ROOT_DIR, [string]$MinGWDir = $env:MINGW_ROOT_DIR)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
function Run([string]$Tool, [string[]]$Arguments) {
    & $Tool @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool failed (exit $LASTEXITCODE)." }
}
try {
    Set-Location $PSScriptRoot
    # Qt Online Installer defaults; explicit paths also work.
    if (-not $QtDir) {
        $candidates = @(Get-ChildItem 'C:\Qt' -Directory -ErrorAction SilentlyContinue |
            ForEach-Object { Join-Path $_.FullName 'mingw_64' } |
            Where-Object { Test-Path $_ } | ForEach-Object { Get-Item $_ } |
            Sort-Object { try { [version]$_.Parent.Name } catch { [version]'0.0' } } -Descending)
        if ($candidates.Count -gt 0) { $QtDir = $candidates[0].FullName }
    }
    if (-not $QtDir -or -not (Test-Path "$QtDir\lib\cmake\Qt6\Qt6Config.cmake")) {
        throw 'Qt 6 MinGW 64-bit was not found. Install Qt 6.8 or newer with its matching MinGW kit from https://www.qt.io/download-qt-installer-oss, then rerun. Or pass -QtDir C:\Qt\6.8.3\mingw_64.'
    }
    $QtDir = (Resolve-Path $QtDir).Path
    $qtRoot = Split-Path (Split-Path $QtDir -Parent) -Parent
    # qtenv2.bat names the compiler shipped with this specific Qt kit.
    if (-not $MinGWDir -and (Test-Path "$QtDir\bin\qtenv2.bat")) {
        $environmentScript = Get-Content "$QtDir\bin\qtenv2.bat" -Raw
        $match = [regex]::Match($environmentScript, 'Tools[\\/](mingw\w+)')
        if ($match.Success) { $MinGWDir = Join-Path $qtRoot ('Tools\' + $match.Groups[1].Value) }
    }
    if (-not $MinGWDir -or -not (Test-Path "$MinGWDir\bin\g++.exe")) {
        throw 'Matching MinGW compiler was not found. Install the MinGW component supplied with this Qt version, or pass -MinGWDir C:\Qt\Tools\mingw1310_64.'
    }
    $MinGWDir = (Resolve-Path $MinGWDir).Path
    $env:PATH = "$QtDir\bin;$MinGWDir\bin;$qtRoot\Tools\CMake_64\bin;$qtRoot\Tools\Ninja;$env:PATH"
    $cmake = (Get-Command cmake.exe -ErrorAction Stop).Source
    $ninja = (Get-Command ninja.exe -ErrorAction Stop).Source
    $build = Join-Path $PSScriptRoot 'build-windows-qt'
    $dist = Join-Path $PSScriptRoot 'dist\Calculator'
    Run $cmake @('-S', '.', '-B', $build, '-G', 'Ninja', "-DCMAKE_MAKE_PROGRAM=$ninja", '-DCMAKE_BUILD_TYPE=Release', "-DCMAKE_PREFIX_PATH=$QtDir", "-DCMAKE_CXX_COMPILER=$MinGWDir/bin/g++.exe", '-DCALCULATOR_BUILD_TESTS=OFF')
    Run $cmake @('--build', $build, '--parallel')
    if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
    Run $cmake @('--install', $build, '--prefix', $dist, '--config', 'Release')
    # Ensure GCC runtime libraries are present even if windeployqt misses PATH.
    foreach ($dll in @('libgcc_s_seh-1.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll')) {
        if (Test-Path "$MinGWDir\bin\$dll") { Copy-Item "$MinGWDir\bin\$dll" $dist }
    }
    Copy-Item 'README.md' "$dist\README.md"
    # Keep Qt's license alongside redistributed libraries.
    $licenseDirs = @("$QtDir\licenses", "$QtDir\LICENSES")
    foreach ($dir in $licenseDirs) {
        if (Test-Path $dir) { Copy-Item $dir "$dist\licenses" -Recurse -Force; break }
    }
    Compress-Archive -Path $dist -DestinationPath 'dist\Calculator-Windows-x64.zip' -Force
    Write-Host "`nReady: $dist\Calculator.exe" -ForegroundColor Green
    Write-Host 'Portable archive: dist\Calculator-Windows-x64.zip'
    Write-Host 'Extract the whole ZIP before launching Calculator.exe. Keep its DLLs and platforms folder.'
    Start-Process explorer.exe -ArgumentList ('"' + $dist + '"')
} catch {
    Write-Host "`nBuild failed: $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
