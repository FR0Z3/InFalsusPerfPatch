#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BOTTLES_ROOT="$HOME/Library/Application Support/CrossOver/Bottles"

detect_crossover_wine() {
    if [[ -n "${CROSSOVER_WINE:-}" ]]; then
        echo "$CROSSOVER_WINE"
        return
    fi
    local candidates=(
        "/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine"
        "$HOME/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine"
    )
    for c in "${candidates[@]}"; do
        if [[ -x "$c" ]]; then
            echo "$c"
            return
        fi
    done
    echo "${candidates[0]}"
}

auto_detect_game() {
    local bottle_name="${INFALSUS_BOTTLE:-}"
    local bottle_dir="${INFALSUS_BOTTLE_DIR:-}"
    local game_dir="${INFALSUS_GAME_DIR:-}"

    if [[ -n "$game_dir" ]]; then
        if [[ -z "$bottle_name" && "$game_dir" == *"/CrossOver/Bottles/"* ]]; then
            local tail="${game_dir#*/CrossOver/Bottles/}"
            bottle_name="${tail%%/*}"
        fi
        bottle_name="${bottle_name:-Steam}"
        bottle_dir="${bottle_dir:-$BOTTLES_ROOT/$bottle_name}"
        BOTTLE_NAME="$bottle_name"
        BOTTLE_DIR="$bottle_dir"
        GAME_DIR="$game_dir"
        return
    fi

    # 1. Try explicit bottle or default Steam bottle first
    local preferred="${bottle_name:-Steam}"
    local pref_dir="${bottle_dir:-$BOTTLES_ROOT/$preferred}"
    local pref_game="$pref_dir/drive_c/Program Files (x86)/Steam/steamapps/common/In Falsus"
    if [[ -f "$pref_game/infalsus.exe" && -f "$pref_game/GameAssembly.dll" ]]; then
        BOTTLE_NAME="$preferred"
        BOTTLE_DIR="$pref_dir"
        GAME_DIR="$pref_game"
        return
    fi

    # 2. Auto-scan all CrossOver bottles for In Falsus
    if [[ -d "$BOTTLES_ROOT" ]]; then
        local found_exe=""
        found_exe="$(find "$BOTTLES_ROOT" -maxdepth 8 -name "infalsus.exe" 2>/dev/null | head -n 1 || true)"
        if [[ -n "$found_exe" ]]; then
            local found_dir
            found_dir="$(dirname "$found_exe")"
            local rel="${found_dir#$BOTTLES_ROOT/}"
            BOTTLE_NAME="${rel%%/*}"
            BOTTLE_DIR="$BOTTLES_ROOT/$BOTTLE_NAME"
            GAME_DIR="$found_dir"
            return
        fi
    fi

    # Fallback (will report helpful error in check_game_dir)
    BOTTLE_NAME="$preferred"
    BOTTLE_DIR="$pref_dir"
    GAME_DIR="$pref_game"
}

CROSSOVER_WINE="$(detect_crossover_wine)"
auto_detect_game

PROXY_NAME="hid"
DLL_SRC="$ROOT_DIR/build/${PROXY_NAME}.dll"
if [[ ! -f "$DLL_SRC" && -f "$ROOT_DIR/dist/InFalsusPerfPatch/${PROXY_NAME}.dll" ]]; then
    DLL_SRC="$ROOT_DIR/dist/InFalsusPerfPatch/${PROXY_NAME}.dll"
fi
INI_SRC="$ROOT_DIR/config/infalsus_perf_fix.ini"
DLL_DST="$GAME_DIR/${PROXY_NAME}.dll"
LEGACY_WINHTTP_DST="$GAME_DIR/winhttp.dll"
INI_DST="$GAME_DIR/infalsus_perf_fix.ini"
LOG_DST="$GAME_DIR/infalsus_perf_fix.log"
LEGACY_INI_DST="$GAME_DIR/infalsus_mouse_fix.ini"
LEGACY_LOG_DST="$GAME_DIR/infalsus_mouse_fix.log"
REG_KEY='HKCU\Software\Wine\AppDefaults\infalsus.exe\DllOverrides'

check_game_dir() {
    if [[ ! -f "$GAME_DIR/infalsus.exe" || ! -f "$GAME_DIR/GameAssembly.dll" ]]; then
        echo "[ERROR] In Falsus installation not found at:" >&2
        echo "        $GAME_DIR" >&2
        echo "        Override via INFALSUS_BOTTLE=<bottle> or INFALSUS_GAME_DIR=\"/path/to/In Falsus\"" >&2
        exit 1
    fi
}

check_game_not_running() {
    if pgrep -fi 'infalsus\.exe' >/dev/null 2>&1; then
        echo "[WARN] infalsus.exe appears to be running. Please close the game before enabling/disabling ${PROXY_NAME}.dll." >&2
        exit 1
    fi
}

# Read-only binary fingerprint check: returns 0 ONLY if the file is a legacy
# InFalsusPerfPatch / InFalsusMouseFix winhttp.dll, NEVER if it is BepInEx/Doorstop or unknown.
is_legacy_perfpatch_winhttp() {
    local target="$1"
    [[ -f "$target" ]] || return 1
    python3 - "$target" << 'PYEOF'
import sys

path = sys.argv[1]
try:
    with open(path, "rb") as f:
        data = f.read()
except OSError:
    sys.exit(1)

doorstop_markers = [
    b"doorstop_config",
    b"d\x00o\x00o\x00r\x00s\x00t\x00o\x00p\x00_\x00c\x00o\x00n\x00f\x00i\x00g\x00",
    b"UnityDoorstop",
    b"U\x00n\x00i\x00t\x00y\x00D\x00o\x00o\x00r\x00s\x00t\x00o\x00p\x00",
    b"BepInEx",
]
if any(m in data for m in doorstop_markers):
    sys.exit(1)

perfpatch_markers = [
    b"In Falsus Performance Patch",
    b"In Falsus Mouse Fix",
    b"infalsus_perf_fix.ini",
    b"i\x00n\x00f\x00a\x00l\x00s\x00u\x00s\x00_\x00p\x00e\x00r\x00f\x00_\x00f\x00i\x00x\x00.\x00i\x00n\x00i\x00",
    b"i\x00n\x00f\x00a\x00l\x00s\x00u\x00s\x00_\x00m\x00o\x00u\x00s\x00e\x00_\x00f\x00i\x00x\x00.\x00i\x00n\x00i\x00",
    b"InFalsusModHookInitMutex",
    b"I\x00n\x00F\x00a\x00l\x00s\x00u\x00s\x00M\x00o\x00d\x00H\x00o\x00o\x00k\x00I\x00n\x00i\x00t\x00M\x00u\x00t\x00e\x00x\x00",
]
sys.exit(0 if any(m in data for m in perfpatch_markers) else 1)
PYEOF
}

set_wine_override() {
    local dll_name="${1:-$PROXY_NAME}"
    if [[ -x "$CROSSOVER_WINE" ]]; then
        "$CROSSOVER_WINE" --bottle "$BOTTLE_NAME" reg.exe add "$REG_KEY" /v "$dll_name" /t REG_SZ /d "native,builtin" /f >/dev/null 2>&1
        echo "[OK] Registered CrossOver DllOverride (bottle=$BOTTLE_NAME, infalsus.exe -> ${dll_name}=native,builtin)"
    else
        echo "[WARN] CrossOver wine binary not found at $CROSSOVER_WINE." >&2
        echo "       Please configure WINEDLLOVERRIDES='${dll_name}=n,b' manually if needed." >&2
    fi
}

remove_wine_override() {
    local dll_name="${1:-$PROXY_NAME}"
    if [[ -x "$CROSSOVER_WINE" ]]; then
        "$CROSSOVER_WINE" --bottle "$BOTTLE_NAME" reg.exe delete "$REG_KEY" /v "$dll_name" /f >/dev/null 2>&1 || true
        echo "[OK] Removed CrossOver DllOverride for ${dll_name} (other overrides untouched)"
    fi
}

query_wine_override() {
    local dll_name="${1:-$PROXY_NAME}"
    if [[ -x "$CROSSOVER_WINE" ]]; then
        if "$CROSSOVER_WINE" --bottle "$BOTTLE_NAME" reg.exe query "$REG_KEY" /v "$dll_name" 2>/dev/null | grep -qi 'native,builtin'; then
            echo "active (${dll_name}=native,builtin)"
            return
        fi
    fi
    if [[ -f "$BOTTLE_DIR/user.reg" ]] && grep -A 15 'AppDefaults\\\\infalsus\.exe\\\\DllOverrides' "$BOTTLE_DIR/user.reg" 2>/dev/null | grep -q "\"${dll_name}\"=\"native,builtin\""; then
        echo "active (in user.reg)"
    else
        echo "not set (disabled)"
    fi
}

migrate_legacy_winhttp_if_ours() {
    if [[ ! -f "$LEGACY_WINHTTP_DST" ]]; then
        return
    fi
    if is_legacy_perfpatch_winhttp "$LEGACY_WINHTTP_DST"; then
        rm -f "$LEGACY_WINHTTP_DST"
        echo "[OK] Migrated & removed legacy InFalsusPerfPatch winhttp.dll (now using conflict-free ${PROXY_NAME}.dll)"
        remove_wine_override "winhttp"
    else
        echo "[INFO] Detected external winhttp.dll (e.g., BepInEx/Doorstop) — preserving it & its Wine override untouched!"
    fi
}

cmd_enable() {
    check_game_dir
    check_game_not_running

    if [[ ! -f "$DLL_SRC" ]]; then
        echo "[INFO] ${PROXY_NAME}.dll not found, building from source..."
        "$ROOT_DIR/scripts/build.sh"
        DLL_SRC="$ROOT_DIR/build/${PROXY_NAME}.dll"
    fi

    # Install fresh template or merge existing infalsus_perf_fix.ini (migrating legacy user values if present)
    if [[ ! -f "$INI_DST" ]]; then
        cp "$INI_SRC" "$INI_DST"
        if [[ -f "$LEGACY_INI_DST" ]]; then
            echo "[INFO] Migrating settings from legacy infalsus_mouse_fix.ini -> infalsus_perf_fix.ini"
            python3 - "$INI_DST" "$LEGACY_INI_DST" << 'PYEOF'
import sys

dst_path, legacy_path = sys.argv[1], sys.argv[2]
legacy_vals = {}
in_gen = False
with open(legacy_path, "r", encoding="utf-8", errors="replace") as f:
    for raw in f:
        s = raw.split(";", 1)[0].split("#", 1)[0].strip()
        if not s:
            continue
        if s.startswith("[") and s.endswith("]"):
            in_gen = (s == "[General]")
            continue
        if in_gen and "=" in s:
            k, v = s.split("=", 1)
            k, v = k.strip(), v.strip()
            if k != "gameplay_coalesce_ms":
                legacy_vals[k] = v

with open(dst_path, "r", encoding="utf-8") as f:
    lines = f.readlines()

out = []
in_gen = False
for line in lines:
    s = line.strip()
    if s.startswith("[") and s.endswith("]"):
        in_gen = (s == "[General]")
    elif in_gen and s and not s.startswith(";") and not s.startswith("#") and "=" in s:
        k = s.split("=", 1)[0].strip()
        if k == "enabled":
            out.append("enabled=1\n")
            continue
        if k in legacy_vals:
            out.append(f"{k}={legacy_vals[k]}\n")
            continue
    out.append(line)

with open(dst_path, "w", encoding="utf-8") as f:
    f.writelines(out)
PYEOF
        fi
    else
        python3 - "$INI_DST" "$INI_SRC" << 'PYEOF'
import sys

dst_path, src_path = sys.argv[1], sys.argv[2]
with open(dst_path, "r", encoding="utf-8") as f:
    dst_lines = f.readlines()
with open(src_path, "r", encoding="utf-8") as f:
    src_lines = f.readlines()

template_entries = []
in_gen = False
pending_comments = []
for line in src_lines:
    s = line.strip()
    if s.startswith("[") and s.endswith("]"):
        in_gen = (s == "[General]")
        pending_comments = []
        continue
    if not in_gen:
        continue
    if not s:
        pending_comments = []
        continue
    if s.startswith(";") or s.startswith("#"):
        pending_comments.append(line)
        continue
    if "=" in s:
        key = s.split("=", 1)[0].strip()
        template_entries.append((key, list(pending_comments), line))
        pending_comments = []

out = []
existing_keys = set()
in_gen = False
done_enabled = False
has_general_section = False
general_end_idx = None

for line in dst_lines:
    s = line.strip()
    if s.startswith("[") and s.endswith("]"):
        if in_gen:
            general_end_idx = len(out)
        in_gen = (s == "[General]")
        if in_gen:
            has_general_section = True
    elif in_gen and s and not s.startswith(";") and not s.startswith("#") and "=" in s:
        key = s.split("=", 1)[0].strip()
        existing_keys.add(key)
        if key == "enabled":
            out.append("enabled=1\n")
            done_enabled = True
            continue
    out.append(line)

if in_gen:
    general_end_idx = len(out)

missing_blocks = []
for key, comments, kv_line in template_entries:
    if key == "enabled" and done_enabled:
        continue
    if key not in existing_keys:
        if missing_blocks or (out and out[-1].strip() != ""):
            missing_blocks.append("\n")
        missing_blocks.extend(comments)
        missing_blocks.append("enabled=1\n" if key == "enabled" else kv_line)

if missing_blocks:
    if not has_general_section:
        if out and not out[-1].endswith("\n"):
            out[-1] += "\n"
        out.append("\n[General]\n")
        out.extend(missing_blocks)
    else:
        idx = general_end_idx if general_end_idx is not None else len(out)
        if idx > 0 and not out[idx - 1].endswith("\n"):
            out[idx - 1] += "\n"
        out[idx:idx] = missing_blocks

with open(dst_path, "w", encoding="utf-8") as f:
    f.writelines(out)
PYEOF
    fi

    # Cleanly migrate legacy InFalsusPerfPatch winhttp.dll (strictly preserving BepInEx/Doorstop winhttp.dll)
    migrate_legacy_winhttp_if_ours

    cp -f "$DLL_SRC" "$DLL_DST"
    echo "[OK] Installed proxy DLL: $DLL_DST"

    set_wine_override "$PROXY_NAME"

    echo ""
    echo "============================================================"
    echo "  In Falsus Performance Patch is now ENABLED (${PROXY_NAME}.dll)."
    echo "  - Conflict-free with BepInEx (winhttp.dll) & version.dll mods."
    echo "  - Fixes mouse FPS drops (L1-L5) & audio thread leaks (L6)."
    echo "  - Run './scripts/perfctl.sh disable' to disable cleanly."
    echo "============================================================"
}

cmd_disable() {
    check_game_dir
    check_game_not_running

    if [[ -f "$DLL_DST" ]]; then
        rm -f "$DLL_DST"
        echo "[OK] Removed proxy DLL: $DLL_DST"
    else
        echo "[INFO] ${PROXY_NAME}.dll was already absent."
    fi

    # Never touch winhttp.dll or winhttp Wine override here (may belong to BepInEx!)
    remove_wine_override "$PROXY_NAME"

    echo ""
    echo "============================================================"
    echo "  In Falsus Performance Patch is now DISABLED."
    echo "  - All original game files and BepInEx files remain untouched."
    echo "============================================================"
}

cmd_uninstall() {
    cmd_disable
    # If an old legacy InFalsusPerfPatch winhttp.dll is still around, clean it safely too
    migrate_legacy_winhttp_if_ours
    rm -f "$INI_DST" "$LOG_DST" "$LEGACY_INI_DST" "$LEGACY_LOG_DST"
    echo "[OK] Cleaned up Perf Fix (and legacy Mouse Fix) config & log files."
}

cmd_status() {
    echo "=== In Falsus Performance Patch Status ==="
    echo "Bottle        : $BOTTLE_NAME"
    echo "Game Dir      : $GAME_DIR"
    if [[ -f "$DLL_DST" ]]; then
        echo "Proxy DLL     : INSTALLED (${PROXY_NAME}.dll, $(ls -lh "$DLL_DST" | awk '{print $5}'))"
    else
        echo "Proxy DLL     : NOT INSTALLED (${PROXY_NAME}.dll absent)"
    fi
    if [[ -f "$INI_DST" ]]; then
        local en
        en="$(grep -E '^enabled=' "$INI_DST" | head -n 1 || echo 'enabled=?')"
        echo "Config (.ini) : PRESENT ($en)"
    elif [[ -f "$LEGACY_INI_DST" ]]; then
        local en
        en="$(grep -E '^enabled=' "$LEGACY_INI_DST" | head -n 1 || echo 'enabled=?')"
        echo "Config (.ini) : LEGACY infalsus_mouse_fix.ini ($en)"
    else
        echo "Config (.ini) : NOT PRESENT"
    fi
    echo "Wine Override : $(query_wine_override "$PROXY_NAME")"

    # Coexistence diagnostics
    if [[ -f "$GAME_DIR/doorstop_config.ini" || -d "$GAME_DIR/BepInEx" ]]; then
        echo "BepInEx       : DETECTED (winhttp override: $(query_wine_override "winhttp"))"
    elif [[ -f "$LEGACY_WINHTTP_DST" ]]; then
        if is_legacy_perfpatch_winhttp "$LEGACY_WINHTTP_DST"; then
            echo "Legacy DLL    : OLD InFalsusPerfPatch winhttp.dll found (run 'enable' to migrate to ${PROXY_NAME}.dll)"
        else
            echo "Other Proxy   : external winhttp.dll present (preserved)"
        fi
    else
        echo "BepInEx       : not detected"
    fi

    if [[ -f "$LOG_DST" ]]; then
        echo "--- Last 10 lines of infalsus_perf_fix.log ---"
        tail -n 10 "$LOG_DST"
    fi
}

case "${1:-status}" in
    enable|on|install)   cmd_enable ;;
    disable|off|revert)  cmd_disable ;;
    uninstall|clean)     cmd_uninstall ;;
    status)              cmd_status ;;
    *)
        echo "Usage: $0 {enable|disable|uninstall|status}"
        exit 1
        ;;
esac
