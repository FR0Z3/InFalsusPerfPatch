#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
CORE_BUILD_DIR="$ROOT_DIR/build-core"
LOADER_CSPROJ="$ROOT_DIR/bepinex-loader/InFalsusPerfPatch.BepInEx.csproj"
TS_SRC_DIR="$ROOT_DIR/thunderstore"
TS_STAGE_DIR="$ROOT_DIR/dist/thunderstore_stage"
TS_ZIP="$ROOT_DIR/dist/InFalsusPerfPatch-Thunderstore.zip"

if ! command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1; then
    echo "Error: x86_64-w64-mingw32-g++ not found. Install mingw-w64." >&2
    exit 1
fi
if ! command -v dotnet >/dev/null 2>&1; then
    echo "Error: dotnet SDK not found. Install .NET SDK (6.0+)." >&2
    exit 1
fi

echo "==> 1/4 Building standalone native C++ core (InFalsusPerfPatch.dll)..."
cmake -S "$ROOT_DIR" -B "$CORE_BUILD_DIR" \
    -DCMAKE_SYSTEM_NAME=Windows \
    -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc \
    -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ \
    -DCMAKE_ASM_COMPILER=x86_64-w64-mingw32-gcc \
    -DCMAKE_BUILD_TYPE=Release \
    -DINFALSUS_PROXY_DLL=none
cmake --build "$CORE_BUILD_DIR" -j

NATIVE_DLL="$CORE_BUILD_DIR/InFalsusPerfPatch.dll"
if [[ ! -f "$NATIVE_DLL" ]]; then
    echo "Error: Expected native core not found at $NATIVE_DLL" >&2
    exit 1
fi

echo "==> 2/4 Building thin BepInEx 6 (IL2CPP) C# loader (InFalsusPerfPatch.BepInEx.dll)..."
dotnet restore "$LOADER_CSPROJ" --disable-parallel
dotnet build "$LOADER_CSPROJ" -c Release --no-restore

LOADER_DLL="$ROOT_DIR/bepinex-loader/bin/Release/net6.0/InFalsusPerfPatch.BepInEx.dll"
if [[ ! -f "$LOADER_DLL" ]]; then
    echo "Error: Expected loader DLL not found at $LOADER_DLL" >&2
    exit 1
fi

echo "==> 3/4 Staging Thunderstore package layout..."
rm -rf "$TS_STAGE_DIR" "$TS_ZIP"
mkdir -p "$TS_STAGE_DIR/BepInEx/plugins/InFalsusPerfPatch"

cp "$TS_SRC_DIR/manifest.json" "$TS_STAGE_DIR/manifest.json"
cp "$TS_SRC_DIR/icon.png" "$TS_STAGE_DIR/icon.png"
cp "$TS_SRC_DIR/README.md" "$TS_STAGE_DIR/README.md"
cp "$TS_SRC_DIR/CHANGELOG.md" "$TS_STAGE_DIR/CHANGELOG.md"
cp "$LOADER_DLL" "$TS_STAGE_DIR/BepInEx/plugins/InFalsusPerfPatch/InFalsusPerfPatch.BepInEx.dll"
cp "$NATIVE_DLL" "$TS_STAGE_DIR/BepInEx/plugins/InFalsusPerfPatch/InFalsusPerfPatch.dll"

echo "==> 4/4 Validating Thunderstore metadata, icon & packaging archive..."
python3 - "$TS_STAGE_DIR" << 'PYEOF'
import json, os, re, struct, sys

stage = sys.argv[1]

# 1. Validate manifest.json
with open(os.path.join(stage, "manifest.json"), "r", encoding="utf-8") as f:
    m = json.load(f)
assert re.match(r"^[a-zA-Z0-9_]{1,128}$", m["name"]), f"Invalid name: {m['name']}"
assert re.match(r"^\d+\.\d+\.\d+$", m["version_number"]), f"Invalid semver: {m['version_number']}"
assert 1 <= len(m["description"]) <= 250, f"Description length {len(m['description'])} exceeds 250"
assert isinstance(m["dependencies"], list) and len(m["dependencies"]) >= 1, "Missing dependencies"

# 2. Validate icon.png (must be exact 256x256 PNG)
with open(os.path.join(stage, "icon.png"), "rb") as f:
    hdr = f.read(24)
assert hdr[:8] == b"\x89PNG\r\n\x1a\n", "icon.png is not a valid PNG"
assert hdr[12:16] == b"IHDR", "icon.png missing IHDR"
w, h = struct.unpack(">II", hdr[16:24])
assert (w, h) == (256, 256), f"icon.png must be 256x256, got {w}x{h}"

# 3. Validate native core PE32+ exports
native_path = os.path.join(stage, "BepInEx/plugins/InFalsusPerfPatch/InFalsusPerfPatch.dll")
with open(native_path, "rb") as f:
    data = f.read()
assert data[:2] == b"MZ"
pe_off = struct.unpack_from("<I", data, 0x3C)[0]
assert data[pe_off:pe_off+4] == b"PE\0\0"
machine, num_sec = struct.unpack_from("<HH", data, pe_off + 4)
assert machine == 0x8664
opt_size = struct.unpack_from("<H", data, pe_off + 20)[0]
opt_off = pe_off + 24
dd_off = opt_off + 112
exp_rva, _ = struct.unpack_from("<II", data, dd_off)
secs = []
for i in range(num_sec):
    s = opt_off + opt_size + i * 40
    vsize, vaddr, rsize, roff = struct.unpack_from("<IIII", data, s + 8)
    secs.append((vaddr, max(vsize, rsize), roff))
def r2o(rva):
    for vaddr, span, roff in secs:
        if vaddr <= rva < vaddr + span:
            return roff + (rva - vaddr)
    raise ValueError(hex(rva))
eo = r2o(exp_rva)
nnames = struct.unpack_from("<I", data, eo + 24)[0]
names_rva = struct.unpack_from("<I", data, eo + 32)[0]
no = r2o(names_rva)
exports = []
for i in range(nnames):
    off = r2o(struct.unpack_from("<I", data, no + 4 * i)[0])
    exports.append(data[off:data.index(b"\0", off)].decode("ascii"))
expected = {"PerfFix_Initialize", "PerfFix_InitializeEx", "PerfFix_UpdateRuntimeConfig", "PerfFix_Shutdown", "PerfFix_ShutdownEx"}
assert set(exports) == expected, f"Unexpected native exports: {exports}"

print(f"[PASS] Thunderstore manifest ({m['name']} v{m['version_number']}, desc={len(m['description'])} chars), icon ({w}x{h} PNG), and native C-ABI exports ({sorted(exports)}) verified.")
PYEOF

if command -v zip >/dev/null 2>&1; then
    (cd "$TS_STAGE_DIR" && zip -qr "$TS_ZIP" .)
else
    python3 - "$TS_STAGE_DIR" "$TS_ZIP" << 'PYEOF'
import os, sys, zipfile
src, dst = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED) as zf:
    for root, _, files in os.walk(src):
        for fn in sorted(files):
            full = os.path.join(root, fn)
            zf.write(full, os.path.relpath(full, src))
PYEOF
fi

echo "==> Thunderstore package ready:"
ls -lh "$TS_ZIP"
