#!/bin/sh
# Builds the screens with the real rules engine for a web browser. Needs emscripten.
#   tools/preview/build.sh [output folder]     then open index.html there
set -e
cd "$(dirname "$0")/../.."
OUT=${1:-dist/preview}
JSON=${POT_JSON_INCLUDE:-$(find build* /opt/deps -type d -path '*nlohmann_json*/include' 2>/dev/null | head -1)}
mkdir -p "$OUT/obj"
if [ -z "$POT_SKIP_ENGINE" ]; then
	for f in core/src/*.cpp tools/preview/preview.cpp; do
		echo "$f"
	done | xargs -P "$(nproc)" -I{} sh -c 'em++ -std=c++20 -O2 -fexceptions -Icore/include -I"$1" -c "$2" -o "$3/obj/$(basename "$2").o"' _ "$JSON" {} "$OUT"
	em++ -O2 -fexceptions "$OUT"/obj/*.o -o "$OUT/engine.js" -sSINGLE_FILE=1 -sMODULARIZE=1 -sEXPORT_NAME=PotEngine -sALLOW_MEMORY_GROWTH=1 \
		-sENVIRONMENT=web -sEXPORTED_FUNCTIONS=_pot_start,_pot_handle -sEXPORTED_RUNTIME_METHODS=ccall --embed-file data/SKSE/Plugins/PathOfTamriel@/data
fi
cp -r data/PrismaUI/views/PathOfTamriel/. "$OUT/"
cp tools/preview/preview.js "$OUT/"
sed -i 's#<script src="app.js"></script>#<script src="engine.js"></script><script src="preview.js"></script><script src="app.js"></script>#' "$OUT/index.html"
