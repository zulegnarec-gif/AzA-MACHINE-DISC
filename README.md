# AzA-MACHINE DISC

Plugin VST3 + Standalone de scratch (JUCE 9.0.7, C++17).

## Estructura
```
CMakeLists.txt
Source/
  PluginProcessor.h/.cpp     motor de audio, MIDI, estado
  PluginEditor.h/.cpp        layout de la imagen (lienzo 1040x565 escalable)
  ScratchPatterns.h          curvas de las técnicas e interpolación Hermite
  PadMap.h                   qué hace cada uno de los 20 pads
  UI/LookAndFeel.h           paleta, fuentes, perillas y botones
  UI/TurntableComponent.h    plato, espiral y brazo (60 FPS)
  UI/WaveformPanel.h         visor y AUDIO IN
  UI/PadMatrixComponent.h    matriz de pads
  UI/RotaryKnob.h
Assets/                      fuentes Michroma y Liberation Sans Narrow con su licencia
Tests/Tests.cpp              pruebas de audio/estado y captura de la interfaz
.github/workflows/build.yml  compilación en Windows con GitHub Actions
```

## Compilar en Windows
Requisitos: Visual Studio 2022 o posterior con "Desarrollo para el escritorio con C++",
CMake 3.22+ y Git. Abre "x64 Native Tools Command Prompt" en la carpeta del proyecto:

```
cmake -B build -A x64
cmake --build build --config Release --parallel
```
La primera vez descarga JUCE. Si ya lo tienes: añade `-DJUCE_DIR_LOCAL=C:\ruta\JUCE`.

Resultado:
- `build\AzAMachineDisc_artefacts\Release\VST3\AzA-MACHINE DISC.vst3`
- `build\AzAMachineDisc_artefacts\Release\Standalone\AzA-MACHINE DISC.exe`

Sin Visual Studio: sube la carpeta a un repositorio de GitHub y descarga el resultado
desde la pestaña Actions.

## Instalar
Copia la carpeta completa `AzA-MACHINE DISC.vst3` a `C:\Program Files\Common Files\VST3\`
(pide permisos de administrador).

**FL Studio:** Options > Manage plugins > Find installed plugins. Aparece en los efectos;
insértalo en un slot del Mixer.
Para MIDI: en el engranaje del wrapper pon un "Input port" (p. ej. 1); añade un canal
MIDI Out con el mismo puerto y toca desde él.

**Fender Studio Pro:** reinicia el programa; si no aparece, revisa
Studio Pro > Options > Locations > VST Plug-ins. Arrástralo a los inserts de una pista.
Para MIDI: crea una pista de instrumento y elige AzA-MACHINE DISC como su salida.

## Uso
| Control | Función |
|---|---|
| LOAD / arrastrar / carpeta | Cargar WAV, AIFF, FLAC, OGG o MP3 |
| SAMPLE | Graba la entrada (hasta 10 s) al disco. Se guarda dentro del proyecto |
| SLICE | Pone los cues en los ataques del audio |
| SCRATCH MODE | OFF / HOLD (mientras mantienes) / LATCH (clic on/off) / SYNC (siempre) |
| BABY CHIRP FLARE TEAR (perillas) | Profundidad del movimiento. FLARE también rige ORBIT; BABY rige TRANSFORM |
| TRANSFORM (texto) | Activa la técnica Transform |
| SCRATCH RATE (texto) | Clic: ciclo de 1/2, 1/4, 1/8 o 1/16 |
| TIME / FX DRY/WET | Tiempo y nivel del eco sincronizado |
| CROSSFADE | Mezcla AUDIO IN / disco. Al centro suenan ambos al 100 % |
| CUT / ATTACK | Izquierda: corte seco. Derecha: suave |
| Disco | Arrastra con el ratón para scratch manual |
| Interruptor metálico | Detiene la aguja |
| 33 / 45 | Revoluciones |
| Fila inferior (1 a 6) | PLAY, BRAKE, REVERSE, SYNC, ONE SHOT, MUTE AUDIO IN |
| Pads de cue | Clic derecho: fija el cue en la posición actual |

MIDI: notas 36-55 = pads 1 a 20; CC1 (modwheel) mueve el disco; pitch bend lo empuja.

Con SYNC activo, el disco sigue el transporte del DAW: con el DAW parado solo suena
mientras mantienes un pad.

## Licencia de JUCE
JUCE es AGPLv3 o licencia comercial (hay un nivel gratuito con límite de ingresos).
Revisa https://juce.com antes de vender el plugin.
