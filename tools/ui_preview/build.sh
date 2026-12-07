#!/bin/bash
# Renders the in-game menu (src/Menu.cpp and what it draws with) outside the game, a PNG per tab, so its layout can be
# looked at and checked: the game's calls are stood in for (stubs.cpp), ImGui draws, and a small software rasterizer
# (main.cpp) paints the frame. Needs ImGui 1.90.1's sources (IMGUI=...), nlohmann/json and stb_image.h.
#   IMGUI=/path/to/imgui JSON_INC=/path/with/nlohmann ./build.sh [sample.json] [tabs...]
set -e
HERE=$(cd "$(dirname "$0")" && pwd); SRC="$HERE/../../src"; OUT="$HERE/out"; mkdir -p "$OUT/obj"
[ -f "$HERE/stb_image.h" ] || curl -sfL -o "$HERE/stb_image.h" https://raw.githubusercontent.com/nothings/stb/master/stb_image.h
for f in "$SRC/Menu.cpp" "$SRC/Editor.cpp" "$SRC/Book.cpp" "$SRC/Reader.cpp" "$SRC/Rules.cpp" "$HERE/stubs.cpp" "$HERE/main.cpp" \
         "$IMGUI/imgui.cpp" "$IMGUI/imgui_draw.cpp" "$IMGUI/imgui_tables.cpp" "$IMGUI/imgui_widgets.cpp"; do
  g++ -std=c++23 -O1 -w -DDATA_DIR="\"$HERE/../../data/SKSE/Plugins/Hearthquill\"" -include "$HERE/PCH.h" -I"$HERE" -I"$JSON_INC" -I"$SRC" -I"$IMGUI" \
      -c "$f" -o "$OUT/obj/$(basename "$f" .cpp).o"
done
g++ -o "$OUT/ui" "$OUT"/obj/*.o
S=${1:-$HERE/sample.json}; [ $# -gt 0 ] && shift
TABS=("$@"); [ ${#TABS[@]} -gt 0 ] || TABS=(desk prev bind lib print sound); "$OUT/ui" "$S" "$OUT" "${TABS[@]}"
python3 -c "import glob; from PIL import Image; [Image.open(p).save(p[:-4]+'.png') for p in glob.glob('$OUT/*.ppm')]"
