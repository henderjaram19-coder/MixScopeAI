#!/bin/bash
# Compila, prueba e instala en las carpetas de plugins del usuario.
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
ctest --test-dir build -C Release --output-on-failure
A=build/VisionX_artefacts/Release
mkdir -p ~/Library/Audio/Plug-Ins/{VST3,Components}
cp -R "$A/VST3/VISION X.vst3" ~/Library/Audio/Plug-Ins/VST3/
cp -R "$A/AU/VISION X.component" ~/Library/Audio/Plug-Ins/Components/
