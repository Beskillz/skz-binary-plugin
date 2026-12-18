# Arma el instalador de SKZ BINARY con Inno Setup 6, a partir de lo que dejó armar.ps1 en C:\dev\skzb-build.
# Uso: powershell -ExecutionPolicy Bypass -File instalador\armar_instalador.ps1 [-Config Release] [-Previa] [-Armado C:\dev\skzb-build]
# Solo lo ARMA (queda en instalador\out): no instala ni publica nada. -Previa arma una copia que no instala nada (para mirar las pantallas).
# Desde la 0.3.1 es el instalador con la temática de SKZ COSMOS: oscuro, «seguime» y el
# avatar bailando al final. El arte (fondo, lateral y los cuadros del avatar) sale de instalador\armar_arte.py: si falta, lo arma.
param([string]$Config = 'Release', [switch]$Previa, [string]$Armado = 'C:\dev\skzb-build')
$ErrorActionPreference = 'Stop'
$raiz = Split-Path $PSScriptRoot -Parent
$version = (Get-Content (Join-Path $raiz 'VERSION') -TotalCount 1).Trim()
$artefactos = "$Armado\SKZBinary_artefacts\$Config"
if (-not $Previa) {
  foreach ($p in @("$artefactos\VST3\SKZ BINARY.vst3", "$artefactos\CLAP\SKZ BINARY.clap", "$artefactos\Standalone\SKZ BINARY.exe")) {
    if (-not (Test-Path $p)) { throw "Falta $p : corré primero armar.ps1" }
  }
  # que no salga un instalador con el número nuevo y el plugin viejo adentro
  $adentro = (Get-Item "$artefactos\Standalone\SKZ BINARY.exe").VersionInfo.FileVersion
  if ($adentro -notlike "$version*") { throw "La app armada dice $adentro y VERSION dice $version : corré armar.ps1" }
  foreach ($p in @('SKZ-BINARY-instructivo.pdf', 'SKZ-BINARY-manual-en.pdf')) {
    if (-not (Test-Path (Join-Path $raiz "instructivo\$p"))) { throw "Falta instructivo\$p : corré herramientas\instructivo\armar.py" }
  }
}
$arte = "$Armado\instalador-arte"
if (-not (Test-Path "$arte\av095.bmp") -or (Get-Item "$arte\av095.bmp").LastWriteTime -lt (Get-Item (Join-Path $PSScriptRoot 'armar_arte.py')).LastWriteTime) {
  & py (Join-Path $PSScriptRoot 'armar_arte.py') $arte
  if ($LASTEXITCODE) { throw "armar_arte.py: $LASTEXITCODE" }
}
$iscc = @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe", "$env:ProgramFiles\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw 'No encuentro ISCC.exe (Inno Setup 6)' }
$extra = @(); if ($Previa) { $extra += '/DPrevia' }
& $iscc "/DAppVersion=$version" "/DArtefactos=$artefactos" "/DArte=$arte" @extra (Join-Path $PSScriptRoot 'skz-binary.iss') | Select-Object -Last 3
if ($LASTEXITCODE) { throw "ISCC: $LASTEXITCODE" }
$nombre = if ($Previa) { 'SKZ-BINARY-previa.exe' } else { "SKZ-BINARY-$version-instalador.exe" }
$salida = Get-Item (Join-Path $PSScriptRoot "out\$nombre")
"{0} · {1:N0} bytes · sha256 {2}" -f $salida.FullName, $salida.Length, (Get-FileHash $salida.FullName -Algorithm SHA256).Hash.ToLower()
