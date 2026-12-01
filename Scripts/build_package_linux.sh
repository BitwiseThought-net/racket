#!/usr/bin/env bash
# Packages a standalone Linux build. Usage: UE_ROOT=/path/to/UE_5.x ./Scripts/build_package_linux.sh
set -euo pipefail
: "${UE_ROOT:?Set UE_ROOT to your Unreal Engine install folder}"
PROJ="$(cd "$(dirname "$0")/.." && pwd)/DiaphragmPachinko.uproject"
"$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun \
  -project="$PROJ" -platform=Linux -clientconfig=Development \
  -build -cook -stage -pak -archive -archivedirectory="$(dirname "$PROJ")/Packaged"
echo "Done. Run: Packaged/Linux/DiaphragmPachinko.sh"
