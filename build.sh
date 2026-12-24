#!/usr/bin/env bash
# Builds Dusky (VST3, AU, Standalone) in Release, runs the DSP tests and installs the plugins.
set -euo pipefail
cd "$(dirname "$0")"

command -v cmake >/dev/null || { echo "CMake is missing. Install it with: brew install cmake"; exit 1; }

ARGS=(-DCMAKE_BUILD_TYPE=Release)
if [ -n "${DUSKY_JUCE_PATH:-}" ]; then ARGS+=("-DDUSKY_JUCE_PATH=${DUSKY_JUCE_PATH}"); fi

cmake -S . -B build "${ARGS[@]}"
cmake --build build --config Release -j "$(sysctl -n hw.ncpu 2>/dev/null || nproc)"
ctest --test-dir build --output-on-failure -C Release

echo
echo "Done. Dusky is installed in ~/Library/Audio/Plug-Ins (VST3 and Components). Rescan plugins in your DAW."
