# MixScope AI (Fase 1)

Analizador de canciones de referencia: VST3, AU y Standalone. Todo local.

## Qué hace
- Abrir o arrastrar WAV, AIFF, FLAC, MP3 y M4A (MP3/M4A mediante CoreAudio).
- Forma de onda, reproducir/pausa, loop, zoom (rueda), selección (arrastrar).
- Peak, RMS, True Peak (4x), LUFS I/M/S y Crest de la canción y de la selección.
- Parado, deja pasar el Master sin cambios. **Al reproducir, sustituye el Master por la referencia**, a su nivel original.

## Todavía no
Separación por IA, mixer, Reference Match, espectro, pestañas, exportación y caché.

## Compilar en tu Mac
Instala Xcode y CMake, y ejecuta `./build_macos.sh`.

## Compilar en GitHub
Sube la carpeta (incluida `.github`), abre Actions > build-macos > Run workflow y descarga el artefacto.
Los repositorios privados tienen minutos limitados y macOS consume más; revisa las condiciones actuales.

## Instalar (FL Studio)
- `MixScopeAI.vst3` en `~/Library/Audio/Plug-Ins/VST3/`
- `MixScopeAI.component` en `~/Library/Audio/Plug-Ins/Components/`
- En FL Studio: Options > Manage plugins > Find installed plugins; añádelo como último efecto del Master.
- Si macOS bloquea una descarga: `xattr -dr com.apple.quarantine <ruta>`

## Firma
- Compilación local: se ejecuta en tu equipo sin cuenta de pago.
- Firma ad-hoc (la del script): no identifica al desarrollador.
- Developer ID y notarización: requieren Apple Developer Program (de pago); convienen para distribuir a otras personas.

## Precisión
`Tests/meter_test.cpp` usa senos de amplitud conocida a 44,1, 48 y 96 kHz. No sustituye la batería completa EBU Tech 3341.
RMS: un seno a 0 dBFS marca -3,01. Solo mono/estéreo (de archivos multicanal se miden los dos primeros).

## Licencias
JUCE 8.0.4: AGPLv3 o licencia comercial de JUCE; incluye el SDK VST3. Este proyecto se plantea como AGPL-3.0-only:
añade el archivo LICENSE al crear el repositorio si vas a distribuirlo.
