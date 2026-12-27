#!/bin/sh
# Builds the screens with the real rules engine for a web browser. Needs emscripten.
#   tools/preview/build.sh [output folder]     then open index.html there
set -e
cd "$(dirname "$0")/../.."
OUT=${1:-dist/preview}
JSON=${POT_JSON_INCLUDE:-$(find build* /opt/deps -type d -path '*nlohmann_json*/include' 2>/dev/null | head -1)}
mkdir -p "$OUT/obj"
if [ -z "$POT_SKIP_ENGINE" ]; then
	# Only what changed is compiled again; a changed header compiles everything.
	NEWEST=$(ls -t core/include/pot/*.h | head -1)
	for f in core/src/*.cpp tools/preview/preview.cpp; do
		o="$OUT/obj/$(basename "$f").o"
		if [ ! -e "$o" ] || [ "$f" -nt "$o" ] || [ "$NEWEST" -nt "$o" ]; then echo "$f"; fi
	done | xargs -r -P "$(nproc)" -I{} sh -c 'em++ -std=c++20 -O2 -fexceptions -Icore/include -I"$1" -c "$2" -o "$3/obj/$(basename "$2").o"' _ "$JSON" {} "$OUT"
	em++ -O2 -fexceptions "$OUT"/obj/*.o -o "$OUT/engine.js" -sSINGLE_FILE=1 -sMODULARIZE=1 -sEXPORT_NAME=PotEngine -sALLOW_MEMORY_GROWTH=1 \
		-sENVIRONMENT=web -sEXPORTED_FUNCTIONS=_pot_start,_pot_handle -sEXPORTED_RUNTIME_METHODS=ccall --embed-file data/SKSE/Plugins/PathOfTamriel@/data
fi
cp -r data/PrismaUI/views/PathOfTamriel/. "$OUT/"
cp tools/preview/preview.js "$OUT/"
sed -i 's#<script src="app.js"></script>#<script src="engine.js"></script><script src="preview.js"></script><script src="app.js"></script>#' "$OUT/index.html"
sed -i 's#<title>.*#<title>Path of Tamriel screens</title>\n<meta name="claude:search" content="A playable preview of the crafting, skills, stash, loot filter and settings screens of a Skyrim overhaul mod. Craft on made-up gear with the mod'"'"'s real rules in the browser. Dark Nordic look, like an action RPG inventory and crafting bench.">#' "$OUT/index.html"
