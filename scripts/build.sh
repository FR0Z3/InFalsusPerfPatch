#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
PROXY_DLL="${INFALSUS_PROXY_DLL:-hid}"
BUILD_DIR="$ROOT_DIR/build"
DIST_DIR="$ROOT_DIR/dist/InFalsusPerfPatch"
DIST_ZIP="$ROOT_DIR/dist/InFalsusPerfPatch.zip"

case "$PROXY_DLL" in
    hid|winhttp)
        OUT_DLL_NAME="${PROXY_DLL}.dll"
        ;;
    none)
        OUT_DLL_NAME="InFalsusPerfPatch.dll"
        ;;
    *)
        echo "Error: Unsupported INFALSUS_PROXY_DLL='$PROXY_DLL'. Expected: hid, winhttp, or none." >&2
        exit 1
        ;;
esac

if ! command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1; then
    echo "Error: x86_64-w64-mingw32-g++ not found. Install mingw-w64 (e.g. brew install mingw-w64 or apt install mingw-w64)." >&2
    exit 1
fi

echo "==> Configuring CMake (MinGW-w64 x86_64 Release, proxy=$PROXY_DLL)..."
cmake -S "$ROOT_DIR" -B "$BUILD_DIR" \
    -DCMAKE_SYSTEM_NAME=Windows \
    -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc \
    -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ \
    -DCMAKE_ASM_COMPILER=x86_64-w64-mingw32-gcc \
    -DCMAKE_BUILD_TYPE=Release \
    -DINFALSUS_PROXY_DLL="$PROXY_DLL"

echo "==> Building ${OUT_DLL_NAME}..."
cmake --build "$BUILD_DIR" -j

DLL_PATH="$BUILD_DIR/$OUT_DLL_NAME"
if [[ ! -f "$DLL_PATH" ]]; then
    echo "Error: Expected output $DLL_PATH not found." >&2
    exit 1
fi

echo "==> Packaging release archive..."
rm -rf "$DIST_DIR" "$DIST_ZIP"
mkdir -p "$DIST_DIR"
cp "$DLL_PATH" "$DIST_DIR/$OUT_DLL_NAME"
cp "$ROOT_DIR/config/infalsus_perf_fix.ini" "$DIST_DIR/infalsus_perf_fix.ini"

cat > "$DIST_DIR/README.txt" <<'EOF'
In Falsus Performance Patch (hid.dll)
=====================================

Fixes two major performance bugs in In Falsus (Windows, Linux Proton, and
macOS CrossOver/Wine) without modifying any original game files or altering
vanilla gameplay judgment, while staying 100% conflict-free with BepInEx 6
(IL2CPP / winhttp.dll) and other proxy mods (e.g. version.dll):

  1. High-polling-rate mouse FPS drops (Layers 1-5):
     - Skips unused PhysX SyncTransforms, RaycastNonAlloc & Camera.ScreenPointToRay
       during locked-cursor gameplay; caps menu SyncTransforms to 1/frame.
     - Fixes the inverted Cursor.visible boolean bug spamming OS cursor APIs.
     - Caches Display/Screen dimensions and Application.platform on input callbacks.
     - Coalesces redundant MousePosition events in menus only.
     - Batches redundant per-packet cursor Transform/Material visual writes.
  2. Multi-hour FPS degradation, OOM & CrossOver drift (Layers 6 & 8):
     - Fixes GameScene.OnDestroy() leaking 1000 Hz audio clock background threads
       and FMOD handles per song play/retry.
     - Destroys leaked native RenderTexture objects in C2DVideoPlayer.OnDestroy(),
       GenericMeshVideoPlayer.OnDestroy(), and JudgementLineMeshEffect.OnDisable().
  3. Boss CG 2560x1440 VP8 video & post-process overhead (Layer 7):
     - Default-ON hardening: enables VideoPlayer.skipOnDrop=true for identified
       gameplay/Boss clips (preserving startup & title screens) and caps
       oversized 2K video RenderTextures to screen resolution (NEVER skips videos).
     - Optional default-OFF tuning: video_rt_max_height (e.g. 720/540) and
       reduce_post_process_blur (uses built-in downsampled blur path).
  4. FMOD >192 kHz ASIO compatibility & Wine/CrossOver DSP diagnostics (Layer 9):
     - Automatically caps getDriverInfo sample rates >192000 Hz to 192000 Hz so
       high-rate ASIO DACs initialize cleanly without ERR_INVALID_PARAM.
     - Optional default-OFF DSP buffer tuning & INFALSUS_PERFPATCH_FMOD_TRACE=1.
  5. Boss Challenge in-game VFX (Layers 10-11):
     - Default-ON lossless hardening: eliminates per-frame Material LocalKeyword
       OFF->ON thrashing across all 12 Boss SpecialScene_*.Update() controllers.
     - Optional default-OFF tuning: boss_vfx_rt_scale & judgement_vfx_rt_scale
       to downscale heavy URP RenderGraph post-effect RTs on low-spec/CrossOver.

--- Windows Installation ---
1. Open Steam -> Right-click "In Falsus" -> Manage -> Browse local files.
2. Copy BOTH files into the game root directory (next to infalsus.exe):
   - hid.dll
   - infalsus_perf_fix.ini
   (Upgrading from an older winhttp.dll version of InFalsusPerfPatch? Delete the
   old winhttp.dll first — do NOT delete winhttp.dll if it belongs to BepInEx!)
3. Launch the game normally. The fix activates automatically (no hotkey needed).

--- Linux / Steam Deck (Proton) Installation ---
1. Copy hid.dll and infalsus_perf_fix.ini into the game root directory.
2. In Steam -> In Falsus -> Properties -> General -> Launch Options, set:
   - Vanilla / standalone:
     WINEDLLOVERRIDES="hid=n,b" %command%
   - Coexisting with BepInEx 6 (IL2CPP):
     WINEDLLOVERRIDES="winhttp=n,b;hid=n,b" %command%

--- macOS (CrossOver / Whisky / Wine) Installation ---
1. Copy hid.dll and infalsus_perf_fix.ini into the game root directory.
2. Register a per-app Wine DLL override for infalsus.exe: hid = native,builtin
   (CrossOver users can also run scripts/perfctl.sh enable from the source repo;
   it automatically migrates legacy PerfPatch winhttp.dll while preserving BepInEx.)

--- BepInEx 6 (IL2CPP) Coexistence ---
In Falsus uses Unity 6000.3.9f1 (IL2CPP metadata v39), which requires BepInEx 6
Bleeding Edge (build >= #755). Keep BepInEx's winhttp.dll & doorstop_config.ini
untouched and drop hid.dll alongside them. This patch auto-detects BepInEx /
CoreCLR, extends first-run Cpp2IL/Interop timeouts (180s default), and defers
hook installation until after UnityWndClass & IL2CPPChainloader finish.

--- Verification ---
After launching the game, "infalsus_perf_fix.log" will appear in the game folder.
Confirm you see:
  In Falsus Performance Patch starting (hid.dll proxy)
  [OK] Reflected enum CursorMode.Locked = ...
  [OK] Reflected GameScene audio clock tracker: ... -> Layer 6 active
  [OK] Reflected enum InputEventType.MousePosition = ...
  [READY] Installed and activated 36 optimization hooks.

Note: This patch strictly preserves 100% vanilla gameplay judgment — raw gameplay
mouse packets, timestamps, and Flick direction reversals are never altered or coalesced.

--- Uninstall ---
Delete "hid.dll" (and optionally "infalsus_perf_fix.ini" / "infalsus_perf_fix.log")
from the game directory. On Proton/Wine, remove the hid DLL override as well.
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
