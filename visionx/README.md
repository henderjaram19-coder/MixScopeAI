# VISION X 0.1.0

Analizador de audio (VST3 / AU). Nunca escribe en el buffer; latencia 0.

## Incluido
LUFS momentary, short-term e integrated (BS.1770, gating EBU R128), LRA, máximos,
pico entre muestras (4x; 2x desde 96 kHz), sample peak, RMS, PLR, contador > 0 dBFS,
espectro FFT 8192 (suma mono), historial de 60 s, correlación global, anchura, cambio en mono.

## Pendiente
Pestañas, waveform, vectorscope, análisis multibanda y de fase, sidechain, ventanas flotantes,
CSV, perfiles y alertas, cursor con nota musical, escalas K.
Sin validar aún: señales oficiales EBU 3341/3342, pluginval, auval.

## Fórmulas
- M = (L+R)/2, S = (L−R)/2
- Anchura % = 100·√(E_S / (E_M + E_S))  (mono = 0, ruido independiente ≈ 71, antifase = 100)
- Cambio en mono dB = 10·log10(E_M / ((E_L + E_R)/2))
- Ventana de correlación y anchura: exponencial, 300 ms

## Compilar en macOS
Requisitos: Xcode y CMake. Ejecuta `./scripts/build_macos.sh`.
Proyecto Xcode: `cmake -B build-xcode -G Xcode`.

Sin Mac configurado: sube la carpeta a GitHub; la acción "macOS" genera el artefacto VisionX-macOS.

## Instalar en FL Studio
1. Copia `VISION X.vst3` a `~/Library/Audio/Plug-Ins/VST3/` (el script ya lo hace).
2. Options > Manage plugins > Find installed plugins.
3. Insértalo en un canal del Mixer.

Si macOS bloquea un binario descargado: `xattr -dr com.apple.quarantine "ruta/VISION X.vst3"`.

## Licencias
JUCE 8 (se descarga al compilar) se usa bajo AGPLv3 o licencia comercial de JUCE.
Para distribuirlo con código cerrado revisa https://juce.com/legal/juce-8-licence/.
El SDK VST3 incluido en JUCE tiene sus propios términos (Steinberg).
