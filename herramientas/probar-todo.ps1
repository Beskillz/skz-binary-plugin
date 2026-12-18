# Corre TODAS las pruebas de SKZ BINARY, sin sonar y sin tocar nada guardado:
#   1) el programa de consola (el motor, y el .vst3 cargado como lo carga un DAW)   → <Salida>\informe.txt y los WAV para escuchar
#   2) la app, pantalla por pantalla, con los gestos del mouse hechos por programa   → <Salida>\fotos\*.png y *.json
# Uso: powershell -ExecutionPolicy Bypass -File herramientas\probar-todo.ps1 [-Salida C:\dev\skzb-pruebas] [-SoloFotos] [-Solo 06,32] [-Armado C:\dev\skzb-build]
param([string]$Salida = 'C:\dev\skzb-pruebas', [switch]$SoloFotos, [string[]]$Solo = @(), [string]$Armado = 'C:\dev\skzb-build')
$ErrorActionPreference = 'Stop'
$art = $Armado
$probar = Join-Path $PSScriptRoot 'probar.ps1'
if (-not $SoloFotos) {
  & "$art\SKZBinaryPrueba_artefacts\Release\SKZBinaryPrueba.exe" $Salida --vst3 "$art\SKZBinary_artefacts\Release\VST3\SKZ BINARY.vst3" | Select-Object -Last 1
}
$fotos = Join-Path $Salida 'fotos'
if (Test-Path $fotos) { Remove-Item $fotos -Recurse -Force }
$casos = @(
  @{ n = '01-sencillo';          x = 'SKZ_TOCAR=1' },
  @{ n = '02-avanzado-al-reves'; x = 'SKZ_TOCAR=1;SKZ_AVANZADO=1;SKZ_BAJO=2' },
  @{ n = '03-forma-dibujada';    x = 'SKZ_TOCAR=1;SKZ_AVANZADO=1;SKZ_GESTOS=2' },
  @{ n = '04-gestos-app';        x = 'SKZ_TOCAR=1;SKZ_GESTOS=1' },
  @{ n = '05-como-plugin';       x = 'SKZ_COMO_PLUGIN=1;SKZ_AVANZADO=1;SKZ_GESTOS=1' },
  @{ n = '06-emisor';            x = 'SKZ_COMO_PLUGIN=1;SKZ_ROL=bombo;SKZ_GESTOS=1' },
  @{ n = '07-ingles';            x = 'SKZ_TOCAR=1;SKZ_AVANZADO=1;SKZ_IDIOMA=en;SKZ_BAJO=1' },
  @{ n = '08-con-bombo';         x = 'SKZ_TOCAR=1;SKZ_AVANZADO=1;SKZ_DISPARA=bombo' },
  @{ n = '09-version-nueva';     x = 'SKZ_NOVEDAD=0.99.0' },
  @{ n = '10-fix';               x = 'SKZ_TOCAR=1;SKZ_FIX_PRUEBA=prueba del FIX hecha por programa' },
  @{ n = '11-grande';            x = 'SKZ_TOCAR=1;SKZ_AVANZADO=1;SKZ_TAMANO=1.5' },
  @{ n = '12-chica';             x = 'SKZ_TOCAR=1;SKZ_TAMANO=0.7' },
  @{ n = '13-parado';            x = '' },
  @{ n = '14-lfo';               x = 'SKZ_TOCAR=1;SKZ_AVANZADO=1;SKZ_FORMA=12;SKZ_RITMO=1;SKZ_LFO=0.1,0.5,0.3,0.4' },
  @{ n = '15-plugin-recien-puesto'; x = 'SKZ_COMO_PLUGIN=1' },
  @{ n = '16-plugin-con-bombo';  x = 'SKZ_COMO_PLUGIN=1;SKZ_DISPARA=bombo;SKZ_AVANZADO=1' },
  @{ n = '17-plugin-con-bombo-ingles'; x = 'SKZ_COMO_PLUGIN=1;SKZ_DISPARA=bombo;SKZ_IDIOMA=en' },
  @{ n = '18-contratiempo';      x = 'SKZ_TOCAR=1;SKZ_FORMA=5;SKZ_RITMO=2;SKZ_AVANZADO=1' },
  @{ n = '19-regla-un-compas';   x = 'SKZ_TOCAR=1;SKZ_RITMO=3' },
  @{ n = '20-regla-cuatro-compases'; x = 'SKZ_TOCAR=1;SKZ_RITMO=5;SKZ_AVANZADO=1' },
  @{ n = '21-regla-con-fase';    x = 'SKZ_TOCAR=1;SKZ_AVANZADO=1;SKZ_RITMO=2;SKZ_LFO=0.25,0,0,0' },
  @{ n = '22-fase-auto-sencillo'; x = 'SKZ_TOCAR=1;SKZ_BAJO=2;SKZ_FASE_AUTO=1' },
  @{ n = '23-fase-auto-avanzado'; x = 'SKZ_TOCAR=1;SKZ_AVANZADO=1;SKZ_BAJO=2;SKZ_FASE_AUTO=1;SKZ_DISPARA=bombo' },
  @{ n = '24-fase-auto-cero-ingles'; x = 'SKZ_TOCAR=1;SKZ_AVANZADO=1;SKZ_BAJO=1;SKZ_FASE_AUTO=1;SKZ_FASE_MODO=0;SKZ_FASE_CUANTO=0.5;SKZ_IDIOMA=en' },
  @{ n = '25-fase-auto-plugin-sin-bombo'; x = 'SKZ_COMO_PLUGIN=1;SKZ_FASE_AUTO=1' },
  @{ n = '26-fase-auto-plugin-avanzado'; x = 'SKZ_COMO_PLUGIN=1;SKZ_FASE_AUTO=1;SKZ_AVANZADO=1;SKZ_DISPARA=bombo' },
  @{ n = '27-sin-fase-auto-al-reves'; x = 'SKZ_TOCAR=1;SKZ_BAJO=2;SKZ_DISPARA=bombo' },
  @{ n = '28-sencillo-ritmo-de-avanzado'; x = 'SKZ_TOCAR=1;SKZ_RITMO=7;SKZ_FORMA=9' },
  @{ n = '29-sencillo-ingles';   x = 'SKZ_TOCAR=1;SKZ_IDIOMA=en;SKZ_FORMA=3;SKZ_RITMO=1' },
  @{ n = '30-sencillo-grande';   x = 'SKZ_COMO_PLUGIN=1;SKZ_TAMANO=1.5;SKZ_FORMA=6' },
  @{ n = '31-sencillo-gestos-plugin'; x = 'SKZ_COMO_PLUGIN=1;SKZ_GESTOS=1' },
  @{ n = '32-emisor-nota-justa'; x = 'SKZ_COMO_PLUGIN=1;SKZ_ROL=bombo;SKZ_BOMBO_HZ=43.654;SKZ_GESTOS=1' },
  @{ n = '33-emisor-nota-corrida-ingles'; x = 'SKZ_COMO_PLUGIN=1;SKZ_ROL=bombo;SKZ_BOMBO_HZ=52.9;SKZ_IDIOMA=en' },
  @{ n = '34-emisor-entre-dos-notas'; x = 'SKZ_COMO_PLUGIN=1;SKZ_ROL=bombo;SKZ_BOMBO_HZ=47.45' },
  @{ n = '35-emisor-sin-nota-fija'; x = 'SKZ_COMO_PLUGIN=1;SKZ_ROL=bombo;SKZ_BOMBO_HZ=40,95,0.22' },
  @{ n = '36-emisor-nota-chica'; x = 'SKZ_COMO_PLUGIN=1;SKZ_ROL=bombo;SKZ_BOMBO_HZ=56;SKZ_TAMANO=0.7' },
  @{ n = '37-emisor-puro-golpe'; x = 'SKZ_COMO_PLUGIN=1;SKZ_ROL=bombo;SKZ_BOMBO_HZ=-1' },
  @{ n = '38-fase-auto-buscando'; x = 'SKZ_TOCAR=1;SKZ_BAJO=2;SKZ_FASE_AUTO=1;SKZ_BUSCA=1.2' },
  @{ n = '39-fase-auto-suman';   x = 'SKZ_TOCAR=1;SKZ_BAJO=2;SKZ_FASE_AUTO=1;SKZ_BUSCA=2.8' },
  @{ n = '40-fase-auto-falta-bombo-ingles'; x = 'SKZ_COMO_PLUGIN=1;SKZ_FASE_AUTO=1;SKZ_BUSCA=2.8;SKZ_IDIOMA=en' },
  @{ n = '41-movimiento-0';      x = 'SKZ_TOCAR=1;SKZ_MOVIMIENTO=0' },
  @{ n = '42-movimiento-100';    x = 'SKZ_TOCAR=1;SKZ_MOVIMIENTO=100' },
  @{ n = '43-fase-auto-al-71';  x = 'SKZ_COMO_PLUGIN=1;SKZ_TAMANO=0.71;SKZ_FASE_AUTO=1;SKZ_BUSCA=1.6' }
)
if ($Solo.Count) { $casos = @($casos | Where-Object { @($Solo | ForEach-Object { '{0:00}' -f [int]$_ }) -contains $_.n.Substring(0, 2) }) }
$exe = "$art\SKZBinary_artefacts\Release\Standalone\SKZ BINARY.exe"
foreach ($c in $casos) {
  try { & $probar -Salida $fotos -Nombre $c.n -Extra $c.x -Espera 5 -Exe $exe }
  catch { "$($c.n): FALLÓ · $($_.Exception.Message)" }
}
# lo que dijeron los gestos y la pantalla de cada caso
Get-ChildItem $fotos -Filter *.json | Sort-Object Name | ForEach-Object {
  $j = Get-Content $_.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
  "{0}: {1}x{2} · {3} zonas · pinta en {4} ms · «{5}» {6} · {7} · golpes {8}" -f $_.BaseName, $j.ancho, $j.alto, $j.zonas, [math]::Round([double]$j.msPintar, 2), $j.palabra, $j.db, $j.frase, $j.golpes
  if ([double]$j.cuadrosPorSegundo -gt 0) { '   visor: {0} cuadros por segundo · llegaron tarde {4} de {5} · dibujar solo el visor {2} ms · audio cada {3} ms · pantalla de {6} Hz · {7}' -f [math]::Round([double]$j.cuadrosPorSegundo, 1), [math]::Round([double]$j.peorCuadroMs, 1), [math]::Round([double]$j.msPedazo, 2), [math]::Round([double]$j.periodoAudioMs, 1), $j.cuadrosTarde, $j.cuadrosVistos, [math]::Round([double]$j.hzPantalla), $j.motorDibujo }
  if ($j.regla) { '   regla: ' + $j.regla + ' · ' + $j.grillaVale }
  if ($j.faseAuto) {
    $hizo = @($j.ultimos | Select-Object -Last 4 | ForEach-Object { '{0}:{1}° en el {2} %' -f $_.autoModo, [math]::Round([double]$_.autoGrados), [math]::Round(100 * [double]$_.autoParte) }) -join ', '
    '   fase auto: llave {0} · cuánto {1} · latencia {2} muestras · últimos golpes (modo:giro) {3}' -f $j.faseModo, $j.faseCuanto, $j.latencia, $hizo
  }
  if ($j.notaFrase) { '   nota del bombo: {0} · {1} Hz · {2} cents · firme {3} · {4} golpes · {5}' -f $j.notaBombo, $j.notaHz, $j.notaCents, $j.notaFirme, $j.notaGolpes, $j.notaFrase }
  if ($j.gestos) { '   gestos: ' + $j.gestos }
  if ($j.fix) { '   fix: ' + $j.fix }
}
