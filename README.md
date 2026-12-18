# SKZ BINARY

**Sidechain que se pone y listo, y el bajo en fase con el bombo.** Plugin gratis y de código abierto de
[BE SKILLZ](https://soundcloud.com/beskillz), productor y DJ de Córdoba, Argentina. VST3, CLAP, Audio Unit y app, para Windows y Mac.

![La ventana de SKZ BINARY](herramientas/instructivo/fotos/es/ventana.jpg)

- **Bombea solo**, al tempo del tema, sin rutear nada y sin demora. Una perilla, seis ritmos y 16 formas; o dibujás la tuya.
- **FASE AUTO:** en cada golpe gira la fase de los graves del bajo para que sumen con el bombo. Si no está seguro, no toca nada.
- **La nota del bombo:** puesto en la pista del bombo, dice en qué nota está y cuánto le falta para quedar justo.

**Bajalo:** [skillzacademy.art/binary.html](https://skillzacademy.art/binary.html) · **Instructivo:** [en castellano](instructivo/SKZ-BINARY-instructivo.pdf) ·
[in English](instructivo/SKZ-BINARY-manual-en.pdf) · **Si algo no anda:** el botón FIX del plugin.

*In English: a free, open source sidechain plugin. It pumps by itself at the song tempo (no routing, no latency), aligns the phase of
the bass to the kick hit by hit, and tells you what note your kick is in. The code and its comments are in Spanish; the plugin and the
manual are in both languages.*

## Compilar

Hace falta [JUCE 8.0.17](https://github.com/juce-framework/JUCE) y [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions)
(con sus submódulos) en `libs/JUCE` y `libs/clap-juce-extensions`, más CMake y Ninja. Los commits exactos están en
`.github/workflows/mac.yml`.

- **Windows** (Visual Studio 2022 Build Tools): `powershell -ExecutionPolicy Bypass -File armar.ps1 -Build C:\dev\skz-binary`
- **Mac:** `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build`, y `instalador/armar_pkg.sh build` para el .pkg

Los cuadros del avatar que baila en el instalador de Windows no están acá: `instalador/armar_instalador.ps1` los necesita. El plugin se
compila igual sin eso.

El programa de pruebas (`armar.ps1 -Prueba`, y después `SKZBinaryPrueba.exe carpeta`) pasa audio por el mismo motor del plugin y
comprueba cada cosa contra una cuenta hecha aparte.

| Dónde | Qué |
|---|---|
| `src/Forma.h`, `src/Motor.*` | las formas del bombeo y lo que suena |
| `src/FaseAuto.*` | FASE AUTO: con qué giro los graves del bajo suman más con el bombo |
| `src/NotaBombo.*` | en qué nota está el bombo |
| `src/Emisor.h` | cómo llega el bombo de una pista a la otra sin rutear |
| `src/Editor*.cpp`, `src/Escena.*` | la ventana y lo que se mueve |
| `src/Soporte.h` | los botones FIX y ACTUALIZAR |

## Licencia

Copyright © 2026 Jose Manuel Castelli (BE SKILLZ).

El código es libre: se puede usar, estudiar, cambiar y compartir con la **[GNU Affero General Public License, versión 3](LICENSE)**. Si
repartís una versión cambiada, su código también tiene que quedar abierto con la misma licencia. Va sin ninguna garantía.

Los nombres **SKZ BINARY**, **SKZ MACHINES** y **BE SKILLZ**, el logo y el avatar no entran en esa licencia: si hacés tu versión,
ponele otro nombre, otro ícono y otros códigos de plugin. El código de otros que lleva adentro, con sus licencias, está en
[TERCEROS.txt](TERCEROS.txt).

---

Seguime: [Instagram](https://www.instagram.com/beskillz.music) · [SoundCloud](https://soundcloud.com/beskillz) ·
[Spotify](https://open.spotify.com/artist/3Nhg1M2RXA1gwTpSnS7TW2)
