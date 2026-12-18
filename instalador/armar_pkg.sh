#!/bin/bash
# Arma el instalador de SKZ BINARY para Mac (un .pkg) con lo que dejó la compilación. Se corre EN UNA MAC:
#     instalador/armar_pkg.sh <carpeta de compilación>
# Instala el VST3, el Audio Unit y el CLAP en las carpetas de plugins de la Mac y la app en Aplicaciones.
# OJO: sale SIN la firma de Apple (hace falta la cuenta de desarrollador de Apple, que es paga). Sin firma, la Mac no lo deja
# abrir a la primera: se cierra el aviso, se va a Ajustes del Sistema > Privacidad y seguridad y abajo se toca «Abrir igualmente»
# (en las Mac viejas alcanzaba con clic derecho > Abrir).
# Es el instalador común de la Mac: no lleva la página de «seguime» ni el avatar del de Windows.
set -euo pipefail
BUILD="${1:?falta la carpeta de compilación}"
AQUI="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(head -n 1 "$AQUI/VERSION" | tr -d '\r\n ')"
ART="$BUILD/SKZBinary_artefacts/Release"
RAIZ="$(mktemp -d)"
mkdir -p "$RAIZ/Library/Audio/Plug-Ins/VST3" "$RAIZ/Library/Audio/Plug-Ins/Components" "$RAIZ/Library/Audio/Plug-Ins/CLAP" "$RAIZ/Applications"
cp -R "$ART/VST3/SKZ BINARY.vst3" "$RAIZ/Library/Audio/Plug-Ins/VST3/"
cp -R "$ART/AU/SKZ BINARY.component" "$RAIZ/Library/Audio/Plug-Ins/Components/"
cp -R "$ART/CLAP/SKZ BINARY.clap" "$RAIZ/Library/Audio/Plug-Ins/CLAP/"
cp -R "$ART/Standalone/SKZ BINARY.app" "$RAIZ/Applications/"
# el instructivo en PDF: lo abre el botón «?» del plugin
mkdir -p "$RAIZ/Library/Application Support/SKZ BINARY"
cp "$AQUI/instructivo/SKZ-BINARY-instructivo.pdf" "$AQUI/instructivo/SKZ-BINARY-manual-en.pdf" "$RAIZ/Library/Application Support/SKZ BINARY/"
# la licencia del código (AGPLv3) y las del código de otros: tienen que ir con cada copia
cp "$AQUI/LICENSE" "$RAIZ/Library/Application Support/SKZ BINARY/LICENSE.txt"
cp "$AQUI/TERCEROS.txt" "$RAIZ/Library/Application Support/SKZ BINARY/"
mkdir -p "$AQUI/instalador/out"
SALIDA="$AQUI/instalador/out/SKZ-BINARY-$VERSION-mac.pkg"
# Los paquetes vienen «relocatable» de fábrica: si en la Mac ya había otra copia del plugin en otra carpeta, el instalador
# «actualizaba» esa y la nueva no llegaba a /Library/Audio/Plug-Ins. Con esto cada cosa va siempre a su lugar. Si este paso no
# sale (nunca se probó en una Mac), el instalador se arma igual, a la manera de SKZ COSMOS, que sí está probada.
PLIST="$(mktemp -d)/componentes.plist"
fijos=0
if pkgbuild --analyze --root "$RAIZ" "$PLIST"; then
  while /usr/libexec/PlistBuddy -c "Print :$fijos" "$PLIST" >/dev/null 2>&1; do
    /usr/libexec/PlistBuddy -c "Set :$fijos:BundleIsRelocatable false" "$PLIST" 2>/dev/null \
      || /usr/libexec/PlistBuddy -c "Add :$fijos:BundleIsRelocatable bool false" "$PLIST" || { fijos=0; break; }
    fijos=$((fijos + 1))
  done
fi
echo "Paquetes fijos en su carpeta: $fijos"
/usr/libexec/PlistBuddy -c "Print" "$PLIST" || true
if [ "$fijos" -gt 0 ] && pkgbuild --root "$RAIZ" --component-plist "$PLIST" --identifier com.beskillz.skzbinary --version "$VERSION" --install-location / "$SALIDA"; then
  echo "Instalador armado con los paquetes fijos"
else
  echo "Instalador armado a la manera común"
  rm -f "$SALIDA"
  pkgbuild --root "$RAIZ" --identifier com.beskillz.skzbinary --version "$VERSION" --install-location / "$SALIDA"
fi
echo "Listo: $SALIDA"
shasum -a 256 "$SALIDA"
