# Prueba la app de SKZ BINARY sin tocar nada guardado y SIN SONAR: todo lo que escribe va a la carpeta de salida (SKZ_BINARY_CARPETA),
# la salida va muda (SKZ_MUDO) y no entra el micrófono. Abre la app, espera, saca la foto de la pantalla del plugin, vuelca los números
# (un .json) y se cierra sola. Con -Ventana además saca una foto de la ventana de verdad (PrintWindow: aunque esté tapada, nunca la pantalla).
# Uso: powershell -File herramientas\probar.ps1 -Salida carpeta [-Nombre prueba] [-Espera 5] [-Extra 'SKZ_AVANZADO=1;SKZ_GESTOS=1'] [-Ventana]
#   Lo que se puede pedir en -Extra: SKZ_AVANZADO=1 · SKZ_IDIOMA=en · SKZ_TAMANO=1.25 · SKZ_FORMA=n (0 a 15) · SKZ_RITMO=n · SKZ_DISPARA=tempo|midi|bombo · SKZ_LFO=fase,swing,largo,suave ·
#   SKZ_BAJO=n (0 rodante, 1 notas largas, 2 al revés) · SKZ_TOCAR=1 (arranca el tema de muestra) · SKZ_GESTOS=1|2 (recorre la pantalla como con el mouse) ·
#   SKZ_COMO_PLUGIN=1 (la app se porta como el plugin: aparecen EMISOR/ENTRADA LATERAL, CANAL y el papel) · SKZ_ROL=bombo (la ventanita del emisor) ·
#   SKZ_BOMBO_HZ=43.65 o 43.65,180,0.012 (con los dos de antes: le entra un bombo que cae de 180 a 43,65 Hz, para ver la nota) ·
#   SKZ_LLEGA=lateral · SKZ_NOVEDAD=0.99.0 (simula que hay una versión nueva) · SKZ_FIX_PRUEBA=texto (anota un FIX de prueba, sin mandarlo) ·
#   SKZ_MOVIMIENTO=0 a 100 (cuánto se mueve el dibujo) · SKZ_FASE_AUTO=1 con SKZ_BUSCA=1.6 (las dos ondas de FASE AUTO, quietas en ese segundo).
param([Parameter(Mandatory)][string]$Salida, [string]$Nombre = 'prueba', [double]$Espera = 5, [string]$Extra = '', [switch]$Ventana,
      [string]$Exe = 'C:\dev\skzb-build\SKZBinary_artefacts\Release\Standalone\SKZ BINARY.exe')
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $Salida | Out-Null
$datos = Join-Path $Salida 'datos'
New-Item -ItemType Directory -Force $datos | Out-Null
$vars = @{ SKZ_BINARY_CARPETA = $datos; SKZ_MUDO = '1'; SKZ_CAPTURA = (Join-Path $Salida "$Nombre.png"); SKZ_ESPERA = "$Espera";
           SKZ_VOLCAR = (Join-Path $Salida "$Nombre.json"); SKZ_FIX_CARPETA = (Join-Path $datos 'fix'); SKZ_FIX_MANDAR = '0'; SKZ_INSTRUCTIVO = (Join-Path $datos 'instructivo.txt') }
foreach ($par in ($Extra -split ';')) { if ($par -match '^([^=]+)=(.*)$') { $vars[$matches[1]] = $matches[2] } }
$antes = @{}
foreach ($k in $vars.Keys) { $antes[$k] = [Environment]::GetEnvironmentVariable($k, 'Process'); [Environment]::SetEnvironmentVariable($k, $vars[$k], 'Process') }
try {
  $t0 = Get-Date
  $p = Start-Process -FilePath $Exe -PassThru
  # el gasto con la ventana ya abierta (sin el arranque): entre los 2,5 s y medio segundo antes de la foto
  Start-Sleep -Milliseconds 2500; $p.Refresh(); $c1 = $p.TotalProcessorTime.TotalSeconds; $r1 = Get-Date
  $resto = [int](($Espera - 0.6) * 1000 - ((Get-Date) - $t0).TotalMilliseconds)
  if ($resto -gt 0) { Start-Sleep -Milliseconds $resto }
  $p.Refresh(); $regimen = if ($p.HasExited) { 0 } else { 100 * ($p.TotalProcessorTime.TotalSeconds - $c1) / ((Get-Date) - $r1).TotalSeconds }
  if ($Ventana) {
    Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public class SkzB { [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r); [DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags); public struct RECT { public int L, T, R, B; } }'
    [SkzB]::SetProcessDPIAware() | Out-Null
    $p.Refresh(); $h = $p.MainWindowHandle
    $r = New-Object SkzB+RECT; [SkzB]::GetWindowRect($h, [ref]$r) | Out-Null
    for ($i = 0; $i -lt 10 -and ($r.R - $r.L) -lt 200; $i++) { Start-Sleep -Milliseconds 300; $p.Refresh(); $h = $p.MainWindowHandle; [SkzB]::GetWindowRect($h, [ref]$r) | Out-Null }
    if (($r.R - $r.L) -ge 200) {
      Add-Type -AssemblyName System.Drawing
      $bmp = New-Object System.Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T)
      $g = [System.Drawing.Graphics]::FromImage($bmp)
      $hdc = $g.GetHdc(); [SkzB]::PrintWindow($h, $hdc, 2) | Out-Null; $g.ReleaseHdc($hdc)
      $bmp.Save((Join-Path $Salida "$Nombre-ventana.png"))
    }
  }
  if (-not $p.WaitForExit([int](($Espera + 40) * 1000))) { Stop-Process -Id $p.Id -Force; throw 'La app no se cerró sola' }
  $seg = ((Get-Date) - $t0).TotalSeconds
  $cpu = $p.TotalProcessorTime.TotalSeconds
  "{0}: {1:N1} s abierta · la ventana gasta {2:N1} % de un núcleo (ya abierta; con el arranque, {3:N1} %)" -f $Nombre, $seg, $regimen, (100 * $cpu / $seg)
}
finally {
  foreach ($k in $vars.Keys) { [Environment]::SetEnvironmentVariable($k, $antes[$k], 'Process') }
}
