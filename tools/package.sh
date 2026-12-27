#!/bin/sh
# Puts the whole mod into one zip that Mod Organizer 2 or Vortex can install.
#   tools/package.sh <PathOfTamriel.dll> [output folder]
# Needs the .NET 8 SDK (it makes PathOfTamriel.esp) and Python 3.
set -e
DLL=$(realpath "$1")
cd "$(dirname "$0")/.."
OUT=$(realpath -m "${2:-dist}")
VERSION=$(sed -n 's/^project(PathOfTamriel VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
mkdir -p "$OUT"

cp -r data/. "$STAGE/"
rm -rf "$STAGE/SKSE/Plugins/PathOfTamriel/user"
cp "$DLL" "$STAGE/SKSE/Plugins/PathOfTamriel.dll"
mkdir -p "$STAGE/Docs/Path of Tamriel"
cp LICENSE docs/installing.md docs/configuring.md docs/test-checklist.md "$STAGE/Docs/Path of Tamriel/"
dotnet run --project tools/EspBuilder -c Release -- check data/SKSE/Plugins/PathOfTamriel
dotnet run --project tools/EspBuilder -c Release --no-build -- build "$STAGE/PathOfTamriel.esp"

python3 - "$STAGE" "$OUT/PathOfTamriel-$VERSION.zip" <<'PY'
import os, sys, zipfile
stage, target = sys.argv[1:]
with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for folder, _, files in sorted(os.walk(stage)):
        for name in sorted(files):
            path = os.path.join(folder, name)
            z.write(path, os.path.relpath(path, stage))
print(target, os.path.getsize(target) // 1024, "KB,", len(zipfile.ZipFile(target).namelist()), "files")
PY
