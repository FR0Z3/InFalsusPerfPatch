#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
DIST_DIR="$ROOT_DIR/dist/InFalsusPerfPatch"
DIST_ZIP="$ROOT_DIR/dist/InFalsusPerfPatch.zip"

if ! command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1; then
    echo "Error: x86_64-w64-mingw32-g++ not found. Install mingw-w64 (e.g. brew install mingw-w64 or apt install mingw-w64)." >&2
    exit 1
fi

echo "==> Configuring CMake (MinGW-w64 x86_64 Release)..."
cmake -S "$ROOT_DIR" -B "$BUILD_DIR" \
    -DCMAKE_SYSTEM_NAME=Windows \
    -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc \
    -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ \
    -DCMAKE_ASM_COMPILER=x86_64-w64-mingw32-gcc \
    -DCMAKE_BUILD_TYPE=Release

echo "==> Building winhttp.dll..."
cmake --build "$BUILD_DIR" -j

DLL_PATH="$BUILD_DIR/winhttp.dll"
if [[ ! -f "$DLL_PATH" ]]; then
    echo "Error: Expected output $DLL_PATH not found." >&2
    exit 1
fi

echo "==> Packaging release archive..."
rm -rf "$DIST_DIR" "$DIST_ZIP"
mkdir -p "$DIST_DIR"
cp "$DLL_PATH" "$DIST_DIR/winhttp.dll"
cp "$ROOT_DIR/config/infalsus_perf_fix.ini" "$DIST_DIR/infalsus_perf_fix.ini"

cat > "$DIST_DIR/README.txt" <<'EOF'
In Falsus Performance Patch (winhttp.dll)
=========================================

Fixes two major performance bugs in In Falsus (Windows, Linux Proton, and
macOS CrossOver/Wine) without modifying any original game files or altering
vanilla gameplay judgment:

  1. High-polling-rate mouse FPS drops (Layers 1-5):
     - Skips unused PhysX SyncTransforms, RaycastNonAlloc & Camera.ScreenPointToRay
       during locked-cursor gameplay; caps menu SyncTransforms to 1/frame.
     - Fixes the inverted Cursor.visible boolean bug spamming OS cursor APIs.
     - Caches Display/Screen dimensions and Application.platform on input callbacks.
     - Coalesces redundant MousePosition events in menus only.
     - Batches redundant per-packet cursor Transform/Material visual writes.
  2. Multi-hour FPS degradation / zombie thread leak (Layer 6):
     - Fixes GameScene.OnDestroy() forgetting to stop its 1000 Hz audio clock
       background thread and dispose its FMOD handle, preventing ~1 leaked
       spinning thread per song play/retry.

--- Windows Installation ---
1. Open Steam -> Right-click "In Falsus" -> Manage -> Browse local files.
2. Copy BOTH files into the game root directory (next to infalsus.exe):
   - winhttp.dll
   - infalsus_perf_fix.ini
3. Launch the game normally. The fix activates automatically (no hotkey needed).

--- Linux / Steam Deck (Proton) Installation ---
1. Copy winhttp.dll and infalsus_perf_fix.ini into the game root directory.
2. In Steam -> In Falsus -> Properties -> General -> Launch Options, set:
   WINEDLLOVERRIDES="winhttp=n,b" %command%

--- macOS (CrossOver / Whisky / Wine) Installation ---
1. Copy winhttp.dll and infalsus_perf_fix.ini into the game root directory.
2. Register a per-app Wine DLL override for infalsus.exe: winhttp = native,builtin
   (CrossOver users can also run scripts/perfctl.sh enable from the source repo.)

--- Verification ---
After launching the game, "infalsus_perf_fix.log" will appear in the game folder.
Confirm you see:
  [OK] Reflected enum CursorMode.Locked = ...
  [OK] Reflected GameScene audio clock tracker: ... -> Layer 6 active
  [OK] Reflected enum InputEventType.MousePosition = ...
  [READY] Installed and activated 20 optimization hooks.

Note: This patch strictly preserves 100% vanilla gameplay judgment — raw gameplay
mouse packets, timestamps, and Flick direction reversals are never altered or coalesced.

--- Uninstall ---
Delete "winhttp.dll" (and optionally "infalsus_perf_fix.ini" / "infalsus_perf_fix.log")
from the game directory. On Proton/Wine, remove the winhttp DLL override as well.
EOF

if command -v zip >/dev/null 2>&1; then
    (cd "$ROOT_DIR/dist" && zip -qr "$(basename "$DIST_ZIP")" "$(basename "$DIST_DIR")")
fi

echo "==> Build succeeded:"
ls -lh "$DLL_PATH"
echo "==> Release package ready at: $DIST_DIR"
ls -lh "$DIST_DIR"
if [[ -f "$DIST_ZIP" ]]; then
    ls -lh "$DIST_ZIP"
fi
