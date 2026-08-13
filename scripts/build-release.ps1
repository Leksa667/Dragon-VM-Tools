$ErrorActionPreference = 'Stop'

$projectRoot = Split-Path -Parent $PSScriptRoot
$developerEnvironment = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
$cmake = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$buildDirectory = Join-Path $projectRoot 'build-msvc'
$outputDirectory = Join-Path $projectRoot 'dist'

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = [Security.Principal.WindowsPrincipal]$identity
$isAdministrator = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
Write-Host "Administrator token: $isAdministrator"

New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
$command = "call `"$developerEnvironment`" >nul && `"$cmake`" -S `"$projectRoot`" -B `"$buildDirectory`" -G Ninja -DCMAKE_BUILD_TYPE=Release && `"$cmake`" --build `"$buildDirectory`" --clean-first --parallel && ctest --test-dir `"$buildDirectory`" --output-on-failure"
& cmd.exe /d /c $command
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Copy-Item -LiteralPath (Join-Path $buildDirectory 'DragonVMTools.exe') -Destination (Join-Path $outputDirectory 'DragonVMTools.exe') -Force
$artifact = Get-Item (Join-Path $outputDirectory 'DragonVMTools.exe')
$hash = Get-FileHash $artifact.FullName -Algorithm SHA256
Write-Host "Release: $($artifact.VersionInfo.ProductVersion)"
Write-Host "SHA256: $($hash.Hash)"
