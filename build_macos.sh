 #!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
rm -rf dist && mkdir dist
A=build/MixScopeAI_artefacts/Release
cp -R "$A/VST3/MixScopeAI.vst3" "$A/AU/MixScopeAI.component" "$A/Standalone/MixScopeAI.app" dist/
for b in dist/*; do codesign --force --deep -s - "$b"; done   # firma ad-hoc
ditto -c -k dist MixScopeAI-macOS.zip
