# Mastermind — by Nazari Software

Procesador VST3 para el bus de mezcla (master). Con una sola perilla, **Amount**, aplica una cadena completa: curva de EQ, saturación, compresión multibanda, imagen estéreo y un limitador al final.

## Cadena de señal

1. **Input**: ganancia de entrada y medidor con **zona objetivo** (RMS entre −20 y −14 dBFS).
2. **Curva de firma** (escala con Amount): limpieza bajo 15 Hz, +2,5 dB de graves en 75 Hz, −1,5 dB de "barro" en 280 Hz, +1 dB de presencia en 3,2 kHz y +2 dB de aire en 11 kHz.
3. **Saturación tipo válvula** con sobremuestreo x2 (armónicos pares e impares) y un excitador suave para los agudos.
4. **Compresor multibanda** de 3 bandas (cortes en 150 Hz y 3 kHz, filtros Linkwitz-Riley). A más Amount, umbral más bajo y ratio más alto (de 1,5:1 hasta 3:1), con ganancia de compensación automática.
   - **Detector**: `Internal` (la propia mezcla) o `External` (sidechain desde otra pista).
5. **Imagen estéreo**: graves más mono y medios/agudos un poco más abiertos.
6. **Tone**: Low (shelf 90 Hz), Mid (campana 1,5 kHz) y High (shelf 10 kHz), ±6 dB.
7. **Limiter**: limitador brickwall con lookahead (1,5 ms) y release adaptativo. **Gain** empuja la señal contra el limitador y **Ceiling** fija el pico máximo.
8. **Output**: ganancia final.

Con Amount al 0 % el plugin es neutro: solo queda el filtro de 15 Hz y, si está activado, el limitador.

## Cómo usarlo

1. Pon Mastermind en el **master**, al principio de la cadena.
2. Reproduce la parte más fuerte del tema y ajusta **Input** hasta que el medidor quede dentro de la zona objetivo. El pie de la ventana te avisa si estás bajo o pasado.
3. Sube **Amount** a gusto; el 40–60 % es un buen punto de partida.
4. Corrige el balance con **Tone** y usa **Gain** del limitador para ganar volumen.

Latencia: unos 1,6 ms. El DAW la compensa automáticamente.

## Compilar

Requisitos: CMake 3.22+ y un compilador C++17.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

La primera vez CMake descarga JUCE. El plugin queda en `build/Mastermind_artefacts/Release/VST3/Mastermind.vst3`.

- **GitHub Actions:** el workflow `.github/workflows/build.yml` compila para Windows, macOS y Linux en cada push. Los `.vst3` se descargan desde **Actions → (la ejecución) → Artifacts**.
- **Windows desde Linux (MinGW):** JUCE 8 no compila con MinGW, así que se usa JUCE 7:
  ```bash
  git clone --depth 1 --branch 7.0.12 https://github.com/juce-framework/JUCE.git ../JUCE7
  cmake -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=mingw-toolchain.cmake -DCMAKE_BUILD_TYPE=Release -DMASTERMIND_JUCE_DIR=$PWD/../JUCE7
  cmake --build build-win
  ```
- **Prueba offline** (mide respuesta, picos, latencia y genera una captura de la interfaz): `cmake -B build -DMASTERMIND_BUILD_TESTS=ON` y luego ejecutar `MastermindTest`.

## Instalar

Copia la carpeta `Mastermind.vst3` a:
- **Windows:** `C:\Program Files\Common Files\VST3\`
- **macOS:** `/Library/Audio/Plug-Ins/VST3/`
- **Linux:** `~/.vst3/`

Vuelve a escanear los plugins en tu DAW (en FL Studio: *Options → Manage plugins → Find installed plugins*). Aparece como **Mastermind**, del fabricante **Nazari Software**.

## Personalizar
- Ajustes del sonido (curva, saturación, compresión, ancho): `Source/PluginProcessor.cpp`, función `processBlock` y `updateFilters`.
- Limitador y bloques DSP: `Source/Dsp.h`
- Interfaz: `Source/PluginEditor.cpp`
- Nombre, versión y fabricante: `CMakeLists.txt`
