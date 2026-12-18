# SKZ BINARY · bombeo (sidechain) y fase del bajo contra el bombo, de BE SKILLZ (línea SKZ MACHINES)
# Plugin (VST3 + CLAP; en Mac además Audio Unit) y app suelta con el mismo código. JUCE 8 (AGPLv3) + clap-juce-extensions (MIT).
# Compilar (fuera de esta carpeta, ruta corta):  armar.ps1
cmake_minimum_required(VERSION 3.25)

# Mac: un solo binario para las Mac con Apple Silicon y con Intel, desde macOS 10.14 Mojave, igual que SKZ COSMOS (va antes de project)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.14" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")

file(STRINGS VERSION SKZ_VERSION LIMIT_COUNT 1)
project(SKZBinary VERSION ${SKZ_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE y clap-juce-extensions: los de libs/; si no están, los de SKZ COSMOS, si está al lado.
set(SKZ_LIBS "${CMAKE_CURRENT_SOURCE_DIR}/libs" CACHE PATH "Carpeta con JUCE y clap-juce-extensions")
if(NOT EXISTS "${SKZ_LIBS}/JUCE/CMakeLists.txt")
    set(SKZ_LIBS "${CMAKE_CURRENT_SOURCE_DIR}/../SKZCOSMOS/libs")
endif()
add_subdirectory(${SKZ_LIBS}/JUCE ${CMAKE_BINARY_DIR}/JUCE)
add_subdirectory(${SKZ_LIBS}/clap-juce-extensions ${CMAKE_BINARY_DIR}/clap-juce-extensions EXCLUDE_FROM_ALL)

if(APPLE)
    set(SKZ_FORMATOS AU VST3 Standalone)
else()
    set(SKZ_FORMATOS VST3 Standalone)
endif()

# Los códigos (Bskz / Skzb), el BUNDLE_ID y el CLAP_ID no se cambian nunca: con ellos el DAW reconoce el plugin en los proyectos guardados.
juce_add_plugin(SKZBinary
    PRODUCT_NAME "SKZ BINARY"
    COMPANY_NAME "SKZ MACHINES"
    COMPANY_WEBSITE "https://beskillzmusic.com"
    BUNDLE_ID "com.beskillz.skzbinary"
    PLUGIN_MANUFACTURER_CODE Bskz
    PLUGIN_CODE Skzb
    FORMATS ${SKZ_FORMATOS}
    # Solo cuentan en Mac. La app abre la entrada de sonido de la placa aunque no la use (así es la app de JUCE) y la Mac pregunta
    # si la deja: sin este texto la cerraría de prepo. Va sin tildes a propósito (termina en un archivo de la Mac que no pude probar).
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "SKZ BINARY no necesita la entrada de sonido: se puede no permitir y funciona igual. / SKZ BINARY does not need audio input: you can deny it."
    # El Audio Unit va como efecto común. Por pedir notas MIDI, JUCE lo pondría como «efecto controlado por MIDI» y en Logic no se
    # podría poner en la pista del bajo (iría en el lugar del instrumento). Así, en Logic el disparo por notas no llega; lo demás, sí.
    AU_MAIN_TYPE kAudioUnitType_Effect
    VERSION ${SKZ_VERSION}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Dynamics
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/recursos/icono-512.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/recursos/icono-64.png")

clap_juce_extensions_plugin(TARGET SKZBinary
    CLAP_ID "com.beskillz.skzbinary"
    CLAP_FEATURES audio-effect compressor utility stereo)

set(SKZ_FUENTES
    src/FaseAuto.cpp
    src/Motor.cpp
    src/NotaBombo.cpp
    src/Procesador.cpp
    src/Escena.cpp
    src/Editor.cpp
    src/EditorEscena.cpp
    src/EditorManos.cpp)

target_sources(SKZBinary PRIVATE ${SKZ_FUENTES})

if(MSVC)
    target_compile_options(SKZBinary PRIVATE /utf-8)
endif()

juce_add_binary_data(SKZBinaryRecursos SOURCES
    recursos/logo-beskillz.svg)

target_compile_definitions(SKZBinary PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    SKZ_VERSION="${SKZ_VERSION}"
    # el buzón de los FIX: con esto aparece el botón MANDAR. Vacío = el FIX solo se guarda en la PC.
    SKZ_FIX_BUZON="https://buzon-fix.ia-center.workers.dev/api/fix")

target_link_libraries(SKZBinary
    PRIVATE
        SKZBinaryRecursos
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_cryptography
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# El programa de pruebas (consola): pasa audio por el MISMO procesador del plugin, sin ventana ni placa de sonido, y saca
# números (latencia, apagado idéntico, la curva de cada forma, los cuatro disparos, el emisor con dos copias en cualquier orden,
# el giro, el corrimiento, guardar y abrir, gasto…). Con --vst3 <ruta> además carga el .vst3 armado como lo haría un DAW.
juce_add_console_app(SKZBinaryPrueba PRODUCT_NAME "skzb-prueba")
target_sources(SKZBinaryPrueba PRIVATE
    herramientas/prueba/principal.cpp
    ${SKZ_FUENTES})
# solo en el programa de pruebas: FASE AUTO cuenta en qué se le va el tiempo (el plugin no lo lleva)
target_compile_definitions(SKZBinaryPrueba PRIVATE SKZ_FA_MIDE=1)
if(MSVC)
    target_compile_options(SKZBinaryPrueba PRIVATE /utf-8)
endif()
target_compile_definitions(SKZBinaryPrueba PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
    SKZ_VERSION="${SKZ_VERSION}")
target_link_libraries(SKZBinaryPrueba
    PRIVATE
        SKZBinaryRecursos
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_cryptography
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
set_target_properties(SKZBinaryPrueba PROPERTIES EXCLUDE_FROM_ALL TRUE)
