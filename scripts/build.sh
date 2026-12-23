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

CONFIG_ZH_EXE="$BUILD_DIR/补丁设置.exe"
CONFIG_EN_EXE="$BUILD_DIR/Config.exe"
if [[ "$PROXY_DLL" != "none" ]]; then
    echo "==> Building lightweight Win32 configurators (补丁设置.exe & Config.exe)..."
    WINDRES="${WINDRES:-x86_64-w64-mingw32-windres}"
    "$WINDRES" -c 65001 -I "$ROOT_DIR/tools/config_gui" "$ROOT_DIR/tools/config_gui/app_zh.rc" -O coff -o "$BUILD_DIR/config_gui_zh_res.o"
    "$WINDRES" -c 65001 -I "$ROOT_DIR/tools/config_gui" "$ROOT_DIR/tools/config_gui/app_en.rc" -O coff -o "$BUILD_DIR/config_gui_en_res.o"
    GUI_FLAGS=(
        -std=c++17 -Os -fno-exceptions -fno-rtti
        -ffunction-sections -fdata-sections
        -Wall -Wextra -Wno-unused-parameter
        -mwindows -municode
        -I"$ROOT_DIR/src"
        -s -static -static-libgcc -static-libstdc++
        -Wl,--gc-sections
    )
    GUI_LIBS=(-lcomctl32 -lgdi32 -luser32 -lshell32)
    x86_64-w64-mingw32-g++ "${GUI_FLAGS[@]}" \
        "$ROOT_DIR/tools/config_gui/PatchConfig.cpp" \
        "$BUILD_DIR/config_gui_zh_res.o" \
        -o "$CONFIG_ZH_EXE" "${GUI_LIBS[@]}"
    x86_64-w64-mingw32-g++ "${GUI_FLAGS[@]}" -DCONFIG_LANG_EN \
        "$ROOT_DIR/tools/config_gui/PatchConfig.cpp" \
        "$BUILD_DIR/config_gui_en_res.o" \
        -o "$CONFIG_EN_EXE" "${GUI_LIBS[@]}"
fi

echo "==> Packaging release archive..."
rm -rf "$DIST_DIR" "$DIST_ZIP"
mkdir -p "$DIST_DIR"
cp "$DLL_PATH" "$DIST_DIR/$OUT_DLL_NAME"
cp "$ROOT_DIR/config/infalsus_perf_fix.ini" "$DIST_DIR/infalsus_perf_fix.ini"
if [[ -f "$CONFIG_ZH_EXE" ]]; then
    cp "$CONFIG_ZH_EXE" "$DIST_DIR/补丁设置.exe"
fi
if [[ -f "$CONFIG_EN_EXE" ]]; then
    cp "$CONFIG_EN_EXE" "$DIST_DIR/Config.exe"
fi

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
  6. Windows audio playback device sync & optional auto-follow (Layer 12):
     - Default-ON lossless fix (Layer 12A): syncs Settings UI with FMOD's real
       WASAPI output device (eliminates "UI shows Headphones while sound plays
       on Speakers until switching away and back") and restores reconnected
       WASAPI devices automatically. Never touches ASIO or NOSOUND.
     - Optional default-OFF tuning (Layer 12B): fmod_auto_follow_default_device
       follows Windows' current default WASAPI playback device live.
  7. FMOD-UpdateThread 120 Hz busy-spin fix (Layer 13, default ON, lossless):
     - Eliminates the permanent 100% single-core CPU spin in FMOD-UpdateThread
       while keeping exact 120 Hz FMOD.System.update() timing.
  8. Gameplay VFX blur-pass collapse & idle post-process pruning (Layers 14-15):
     - Optional default-OFF vfx_blur_mode (1 = collapse 16->3 passes & skip 8
       unused transient RTs; 2 = collapse + half-rate cadence) for integrated
       GPUs / macOS CrossOver D3DMetal.
     - Default-ON lossless pruning of inactive URP post-process features.

--- Easy Visual Configuration (No Code / No Manual INI Editing Needed) ---
Double-click "补丁设置.exe" (Chinese) or "Config.exe" (English) in the game
directory to pick a preset or adjust Audio / Graphics / Advanced options, then
click Save.

--- Windows Installation ---
1. Open Steam -> Right-click "In Falsus" -> Manage -> Browse local files.
2. Copy ALL files into the game root directory (next to infalsus.exe):
   - hid.dll
   - infalsus_perf_fix.ini
   - 补丁设置.exe (Chinese visual config tool, optional)
   - Config.exe   (English visual config tool, optional)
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

# Package ZIP via Python zipfile so non-ASCII filenames ("补丁设置.exe") carry
# standard PKWARE UTF-8 flag bit 11 (0x0800) across Windows Explorer, 7-Zip & macOS.
python3 - "$ROOT_DIR/dist" "$DIST_DIR" "$DIST_ZIP" <<'PYEOF'
import os
import sys
import zipfile

dist_root, dist_dir, dist_zip = sys.argv[1], sys.argv[2], sys.argv[3]
with zipfile.ZipFile(dist_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
    for root, dirs, files in os.walk(dist_dir):
        dirs.sort()
        files.sort()
        for name in files:
            full_path = os.path.join(root, name)
            arcname = os.path.relpath(full_path, dist_root).replace(os.sep, "/")
            zf.write(full_path, arcname)
PYEOF

echo "==> Build succeeded:"
ls -lh "$DLL_PATH"
echo "==> Release package ready at: $DIST_DIR"
ls -lh "$DIST_DIR"
if [[ -f "$DIST_ZIP" ]]; then
    ls -lh "$DIST_ZIP"
fi
