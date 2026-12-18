# Arma SKZ BINARY (VST3, CLAP y la app) en una ruta corta fuera del proyecto, con Visual Studio Build Tools + Ninja.
# Uso: powershell -ExecutionPolicy Bypass -File armar.ps1 [-Config Release|Debug] [-SoloApp] [-Prueba] [-Build C:\dev\skzb-build]
#   -SoloApp arma solo la app (más rápido, para probar); -Prueba, solo el programa de pruebas de consola; sin eso arma las tres cosas.
#   -Build, otra carpeta donde armar: lo que se está haciendo para la próxima va en C:\dev\skzb-proxima y no pisa lo de la versión instalada.
param([string]$Config = 'Release', [switch]$SoloApp, [switch]$Prueba, [string]$Build = 'C:\dev\skzb-build')
$ErrorActionPreference = 'Stop'
$fuente = $PSScriptRoot
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw 'No está Visual Studio Build Tools (vswhere).' }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio está, pero sin el compilador de C++.' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
# El compilador habla castellano («Nota: inclusión del archivo») y Ninja usa esa frase para saber qué .h toca cada archivo. Si al
# configurar la consola no está en UTF-8, la «ó» queda mal anotada, los cambios en los .h no se compilan y sale un plugin mezclado.
cmd /c 'chcp 65001 >nul'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
# toma el entorno de vcvars64 en esta sesión
cmd /c "`"$vcvars`" >nul && set" | ForEach-Object { if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($matches[1])" -Value $matches[2] } }
$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake) { $cmake = 'C:\Program Files\CMake\bin\cmake.exe' }
& $cmake -S $fuente -B $build -G Ninja "-DCMAKE_BUILD_TYPE=$Config"
if ($LASTEXITCODE) { throw "cmake configurar: $LASTEXITCODE" }
$frase = (Select-String -Path "$build\CMakeFiles\rules.ninja" -Pattern '^msvc_deps_prefix = (.*)$' -Encoding UTF8 | Select-Object -First 1).Line
if ($frase -notmatch 'inclusión del archivo|including file') { throw "la carpeta $build quedó mal configurada ($frase): los cambios en los .h no se compilarían. Borrala y armá de nuevo." }
# el .rc de los recursos queda viejo cuando cambia la versión: se borra y JUCE lo vuelve a hacer
if (Test-Path $build) { Get-ChildItem $build -Filter '*_resources.rc' -Recurse | Where-Object { $_.DirectoryName -like '*JuceLibraryCode' } | Remove-Item -Force }
$objetivos = if ($Prueba) { @('SKZBinaryPrueba') } elseif ($SoloApp) { @('SKZBinary_Standalone') } else { @('SKZBinary_VST3', 'SKZBinary_Standalone', 'SKZBinary_CLAP') }
& $cmake --build $build --target $objetivos
if ($LASTEXITCODE) { throw "cmake armar: $LASTEXITCODE" }
Get-ChildItem "$build\SKZBinary_artefacts\$Config" -Recurse -Include *.vst3,*.clap,*.exe | Select-Object FullName, Length
