#!/usr/bin/env python3
"""
In Falsus (v1.0.7b, v1.5.0 & v1.5.0b) Read-Only Static Bug Verifier
====================================================================

Independently verifies all 14 documented performance & stability defects directly against a
local copy of `GameAssembly.dll` using only Python 3's standard library.

Supported official Steam builds:
  - v1.0.7b (BuildID 26151514, Unity 6000.3.9f1, IL2CPP metadata v31)
  - v1.5.0  (BuildID 27464125, Unity 6000.6.12f1, IL2CPP metadata v108)
  - v1.5.0b (BuildID 27494335, Unity 6000.6.12f1, IL2CPP metadata v108)

- Strictly read-only: never modifies game files, never executes game code.
- Zero external dependencies: works on Windows, macOS, and Linux.
- Verifies exact PE64 layout, SHA-256 fingerprint, raw x86-64 machine-code
  bytes, `.rdata` constants, and whole-binary `0xE8` call cross-references.

Usage:
    python3 scripts/verify_bugs.py "/path/to/In Falsus/GameAssembly.dll"
    python3 scripts/verify_bugs.py --json "/path/to/In Falsus/GameAssembly.dll"
"""

import argparse
import hashlib
import json
import os
import struct
import sys
from typing import Dict, List, Optional, Tuple

EXPECTED_SHA256_V107B = "0314adaedf482bb9c3d8d300b69e1fa47235aaf618033c03bd631ade567ab98f"
EXPECTED_SHA256_V150 = "36db4bed0b69d17ca230683d76899a363a70e7675abf4b1c5a61e555d2d38dfc"
EXPECTED_SHA256_V150B = "972e0bb6a121b1719f759bbc19741efe84026e81eeb108efc13c09b67e347b7a"
EXPECTED_SHA256 = EXPECTED_SHA256_V107B  # backward-compatible alias
EXPECTED_IMAGE_BASE = 0x180000000

# Verified v1.0.7b (Unity 6000.3.9f1 / IL2CPP) method RVAs
RVA_V107B = {
    "InputManager::OnInputSystemEvent": 0x4D65C0,
    "InputManager::ProcessEventOnInputReceiver": 0x4D72E0,
    "InputManager::Update": 0x4D88F0,
    "InputManager::.ctor": 0x4D9090,
    "AudioClockTracker::StopAndDispose": 0x43D590,
    "AudioClockTracker::.ctor": 0x43D610,
    "AudioClockTracker::WorkerLoop": 0x43DA50,
    "GameScene::OnDestroy": 0x704540,
    "UpdateSkyCursorMat": 0x6740D0,
    "SetGhostCursorPos": 0x676B50,
    "Physics::SyncTransforms": 0x22AD300,
    "Physics::RaycastNonAlloc": 0x22ABA60,
    "Camera::ScreenPointToRay": 0x217F4F0,
    "Cursor::get_visible": 0x21EB2D0,
    "Cursor::set_visible": 0x21EB340,
    "Cursor::get_lockState": 0x21EB2A0,
    "Cursor::set_lockState": 0x21EB300,
    "Display::get_main": 0x21998E0,
    "Display::get_systemWidth": 0x2199B20,
    "Display::get_systemHeight": 0x2199AA0,
    "Screen::get_width": 0x21B6F40,
    "Screen::get_height": 0x21B6E10,
    "Application::get_platform": 0x2178D70,
    "Transform::get_position": 0x22371F0,
    "Transform::set_localPosition": 0x2237BA0,
    "Material::SetFloat(int,float)": 0x21AF3C0,
    "Material::SetTextureOffset(int,Vec2)": 0x21B0F50,
    "Material::SetTextureOffsetImpl": 0x21B0DD0,
    "Material::set_color": 0x21B27F0,
    "ManualResetEventSlim::Set": 0x1967320,
    "Thread::Join()": 0x196F3A0,
    "ManualResetEventSlim::Wait(TimeSpan)": 0x1967830,
    "ManualResetEventSlim::Reset": 0x1967220,
    "TimeSpan::FromMilliseconds": 0x191B5D0,
    "RenderTexture::.ctor(desc)": 0x21DD030,
    "RenderTexture::Release": 0x21DC1C0,
    "Object::Destroy(obj)": 0x220AA10,
    "VideoPlayer::set_targetTexture": 0x25C4640,
    "VideoPlayer::set_skipOnDrop": 0x25C3EC0,
    "FMOD.System::setDSPBufferSize": 0x43BD30,
    "FMOD.System::getDriverInfo": 0x43B6E0,
    "FMOD.System::setSoftwareFormat": 0x43C050,
    "FMOD.System::setDriver": 0x43BDD0,
    "FMOD.System::setCallbackRaw": 0x43BC90,
    "PlayerPrefs::GetString": 0x220EF30,
    "String::op_Inequality": 0x186A5B0,
    "AudioSettings::InvokeOnAudioConfigurationChanged": 0x2174F30,
    "Material::DisableKeyword(LocalKeyword)": 0x21A7930,
    "Material::EnableKeyword(LocalKeyword)": 0x21A7D00,
    "Shader::WarmupAllShaders": 0x21BDCD0,
    "ShaderVariantCollection::WarmUp": 0x22133D0,
    "ShaderVariantCollection::WarmUp_Injected": 0x221343A,
    "Hub::AddRenderGraph": 0x468E50,
    "UniversalRenderer::CreateRenderGraphTexture(desc)": 0x20708B0,
}

# Verified v1.5.0 (Unity 6000.6.12f1 / IL2CPP metadata v108) method RVAs
RVA_V150 = {
    "InputManager::OnInputSystemEvent": 0x4024C0,
    "InputManager::ProcessEventOnInputReceiver": 0x403330,
    "InputManager::Update": 0x404C80,
    "InputManager::.ctor": 0x405BB0,
    "AudioClockTracker::StopAndDispose": 0x369D30,
    "AudioClockTracker::.ctor": 0x36A150,
    "GameScene::OnDestroy": 0x67B640,
    "UpdateSkyCursorMat": 0x5959D0,
    "SetGhostCursorPos": 0x598A80,
    "Physics::SyncTransforms": 0x1F95590,
    "Physics::RaycastNonAlloc": 0x1F94830,
    "Camera::ScreenPointToRay": 0x1E66190,
    "Cursor::get_visible": 0x1EBB360,
    "Cursor::set_visible": 0x1EBB3D0,
    "Cursor::get_lockState": 0x1EBB330,
    "Cursor::set_lockState": 0x1EBB390,
    "Display::get_systemWidth": 0x1E7F940,
    "Display::get_systemHeight": 0x1E7F8C0,
    "Screen::get_width": 0x1EAD1D0,
    "Screen::get_height": 0x1EAD000,
    "Application::get_platform": 0x1E60250,
    "Transform::get_position": 0x1F0E0A0,
    "Transform::set_localPosition": 0x1F0E860,
    "Material::SetFloat(int,float)": 0x1E92CE0,
    "Material::SetTextureOffset(int,Vec2)": 0x1E94560,
    "Material::set_color": 0x1E95C50,
    "ManualResetEventSlim::Set": 0x165F970,
    "Thread::Join()": 0x1666D80,
    "ManualResetEventSlim::Wait(TimeSpan)": 0x165FE90,
    "ManualResetEventSlim::Reset": 0x165F870,
    "TimeSpan::FromMilliseconds": 0x16141A0,
    "RenderTexture::.ctor(desc)": 0x1EC3E50,
    "RenderTexture::Release": 0x1EC3420,
    "Object::Destroy(obj)": 0x1EE4D10,
    "VideoPlayer::set_targetTexture": 0x226AC10,
    "VideoPlayer::set_skipOnDrop": 0x226A620,
    "FMOD.System::setDSPBufferSize": 0x361850,
    "FMOD.System::getDriverInfo": 0x361220,
    "FMOD.System::setSoftwareFormat": 0x361B70,
    "FMOD.System::setDriver": 0x3618F0,
    "FMOD.System::setCallbackRaw": 0x3617B0,
    "PlayerPrefs::GetString": 0x1EE93A0,
    "String::op_Inequality": 0x148F590,
    "Material::DisableKeyword(LocalKeyword)": 0x1E8B810,
    "Material::EnableKeyword(LocalKeyword)": 0x1E8BBA0,
    "Shader::WarmupAllShaders": 0x1EB3750,
    "ShaderVariantCollection::WarmUp": 0x1F05B20,
    "Hub::AddRenderGraph": 0x38DB50,
    "UniversalRenderer::CreateRenderGraphTexture(desc)": 0x1D974E0,
}

# Verified v1.5.0b (BuildID 27494335, Unity 6000.6.12f1 / IL2CPP metadata v108) method RVAs
RVA_V150B = {
    "InputManager::OnInputSystemEvent": 0x402600,
    "InputManager::ProcessEventOnInputReceiver": 0x403470,
    "InputManager::Update": 0x404DC0,
    "InputManager::.ctor": 0x405CF0,
    "AudioClockTracker::StopAndDispose": 0x369D30,
    "AudioClockTracker::.ctor": 0x36A150,
    "GameScene::OnDestroy": 0x67B780,
    "UpdateSkyCursorMat": 0x595B10,
    "SetGhostCursorPos": 0x598BC0,
    "Physics::SyncTransforms": 0x1F96410,
    "Physics::RaycastNonAlloc": 0x1F956B0,
    "Camera::ScreenPointToRay": 0x1E67010,
    "Cursor::get_visible": 0x1EBC1E0,
    "Cursor::set_visible": 0x1EBC250,
    "Cursor::get_lockState": 0x1EBC1B0,
    "Cursor::set_lockState": 0x1EBC210,
    "Display::get_systemWidth": 0x1E807C0,
    "Display::get_systemHeight": 0x1E80740,
    "Screen::get_width": 0x1EAE050,
    "Screen::get_height": 0x1EADE80,
    "Application::get_platform": 0x1E610D0,
    "Transform::get_position": 0x1F0EF20,
    "Transform::set_localPosition": 0x1F0F6E0,
    "Material::SetFloat(int,float)": 0x1E93B60,
    "Material::SetTextureOffset(int,Vec2)": 0x1E953E0,
    "Material::set_color": 0x1E96AD0,
    "ManualResetEventSlim::Set": 0x16607F0,
    "Thread::Join()": 0x1667C00,
    "Thread::Sleep(int)": 0x1668290,
    "Thread::Sleep(TimeSpan)": 0x16681B0,
    "ManualResetEventSlim::Wait(TimeSpan)": 0x1660D10,
    "ManualResetEventSlim::Reset": 0x16606F0,
    "TimeSpan::FromMilliseconds": 0x1615020,
    "RenderTexture::.ctor(desc)": 0x1EC4CD0,
    "RenderTexture::Release": 0x1EC42A0,
    "Object::Destroy(obj)": 0x1EE5B90,
    "VideoPlayer::set_targetTexture": 0x226BA90,
    "VideoPlayer::set_skipOnDrop": 0x226B4A0,
    "FMOD.System::setDSPBufferSize": 0x361850,
    "FMOD.System::getDriverInfo": 0x361220,
    "FMOD.System::setSoftwareFormat": 0x361B70,
    "FMOD.System::setDriver": 0x3618F0,
    "FMOD.System::setCallbackRaw": 0x3617B0,
    "FMOD.System::update": 0x361CA0,
    "PlayerPrefs::GetString": 0x1EEA220,
    "String::op_Inequality": 0x148F4D0,
    "Material::DisableKeyword(LocalKeyword)": 0x1E8C690,
    "Material::EnableKeyword(LocalKeyword)": 0x1E8CA20,
    "Shader::WarmupAllShaders": 0x1EB45D0,
    "ShaderVariantCollection::WarmUp": 0x1F069A0,
    "Hub::AddRenderGraph": 0x38DC90,
    "UniversalRenderer::CreateRenderGraphTexture(desc)": 0x1D98360,
    "BackgroundDiamond::_n": 0x396830,
    "BackgroundDiamond::_M": 0x394930,
    "JudgementLineMeshEffect::_w": 0x39CE60,
    "JudgementLineMeshEffect::_V": 0x39B250,
}

# Backward-compatible alias
RVA = RVA_V107B


class PE64Image:
    def __init__(self, path: str):
        with open(path, "rb") as f:
            self.data = f.read()
        self.size = len(self.data)
        self.sha256 = hashlib.sha256(self.data).hexdigest()

        if self.size < 0x100 or self.data[:2] != b"MZ":
            raise ValueError("Not a valid PE file (missing MZ header)")
        e_lfanew = struct.unpack_from("<I", self.data, 0x3C)[0]
        if e_lfanew + 0x100 > self.size or self.data[e_lfanew : e_lfanew + 4] != b"PE\x00\x00":
            raise ValueError("Not a valid PE file (missing PE signature)")

        machine, num_sec = struct.unpack_from("<HH", self.data, e_lfanew + 4)
        if machine != 0x8664:
            raise ValueError(f"Expected x86-64 PE (0x8664), got 0x{machine:04x}")
        opt_size = struct.unpack_from("<H", self.data, e_lfanew + 20)[0]
        magic = struct.unpack_from("<H", self.data, e_lfanew + 24)[0]
        if magic != 0x20B:
            raise ValueError(f"Expected PE32+ (0x20b), got 0x{magic:04x}")

        self.image_base = struct.unpack_from("<Q", self.data, e_lfanew + 24 + 24)[0]
        self.sections: List[Dict] = []
        sec_off = e_lfanew + 24 + opt_size
        for i in range(num_sec):
            s = sec_off + i * 40
            name = self.data[s : s + 8].rstrip(b"\x00").decode("ascii", errors="replace")
            vsize, vaddr, rsize, roff = struct.unpack_from("<IIII", self.data, s + 8)
            chars = struct.unpack_from("<I", self.data, s + 36)[0]
            self.sections.append(
                {
                    "name": name,
                    "vaddr": vaddr,
                    "vsize": vsize,
                    "roff": roff,
                    "rsize": rsize,
                    "chars": chars,
                }
            )

    def rva_to_offset(self, rva: int) -> int:
        for s in self.sections:
            if s["vaddr"] <= rva < s["vaddr"] + max(s["vsize"], s["rsize"]):
                off = s["roff"] + (rva - s["vaddr"])
                if off < self.size:
                    return off
        raise ValueError(f"RVA 0x{rva:x} not mapped in PE sections")

    def read_bytes(self, rva: int, length: int) -> bytes:
        off = self.rva_to_offset(rva)
        return self.data[off : off + length]

    def resolve_rel32_branch(self, rva: int, expected_opcode: int) -> Optional[int]:
        b = self.read_bytes(rva, 5)
        if len(b) < 5 or b[0] != expected_opcode:
            return None
        rel = struct.unpack_from("<i", b, 1)[0]
        return rva + 5 + rel

    def scan_e8_callers(self, target_rvas: List[int]) -> Dict[int, List[int]]:
        """Single-pass scan over executable sections for E8 rel32 direct calls."""
        wanted = set(target_rvas)
        results: Dict[int, List[int]] = {t: [] for t in target_rvas}
        for s in self.sections:
            # IMAGE_SCN_MEM_EXECUTE = 0x20000000
            if not (s["chars"] & 0x20000000):
                continue
            blob = self.data[s["roff"] : s["roff"] + s["rsize"]]
            vaddr = s["vaddr"]
            pos = 0
            limit = len(blob) - 5
            while True:
                idx = blob.find(b"\xe8", pos)
                if idx == -1 or idx > limit:
                    break
                rel = struct.unpack_from("<i", blob, idx + 1)[0]
                call_rva = vaddr + idx
                tgt = call_rva + 5 + rel
                if tgt in wanted:
                    results[tgt].append(call_rva)
                pos = idx + 1
        return results

    def scan_calls_in_range(self, start_rva: int, end_rva: int, target_map: Dict[int, str]) -> List[Tuple[int, str, int]]:
        blob = self.read_bytes(start_rva, end_rva - start_rva)
        hits: List[Tuple[int, str, int]] = []
        for i in range(len(blob) - 5):
            if blob[i] in (0xE8, 0xE9):
                rel = struct.unpack_from("<i", blob, i + 1)[0]
                call_rva = start_rva + i
                tgt = call_rva + 5 + rel
                if tgt in target_map:
                    hits.append((call_rva, target_map[tgt], tgt))
        return hits


def _base_report(pe: PE64Image, profile: str, build_label: str, expected_sha: str) -> Dict:
    sha_match = pe.sha256 == expected_sha
    report = {
        "profile": profile,
        "build_label": build_label,
        "file_size": pe.size,
        "sha256": pe.sha256,
        "expected_sha256": expected_sha,
        "sha256_match": sha_match,
        "image_base": hex(pe.image_base),
        "sections": [
            {
                "name": s["name"],
                "va": hex(s["vaddr"]),
                "vsize": hex(s["vsize"]),
                "raw_off": hex(s["roff"]),
                "raw_size": hex(s["rsize"]),
            }
            for s in pe.sections
            if s["name"] in (".text", "il2cpp", ".rdata")
        ],
        "checks": [],
    }
    if not sha_match:
        report["warning"] = (
            f"SHA-256 differs from verified {build_label}. "
            "Fixed-RVA checks below may fail if the game was updated."
        )
    return report


def verify_v107b(pe: PE64Image) -> Dict:
    rva = RVA_V107B
    report = _base_report(
        pe,
        profile="v1.0.7b",
        build_label="v1.0.7b / BuildID 26151514 (Unity 6000.3.9f1)",
        expected_sha=EXPECTED_SHA256_V107B,
    )

    xrefs = pe.scan_e8_callers(
        [
            rva["Physics::SyncTransforms"],
            rva["Physics::RaycastNonAlloc"],
            rva["AudioClockTracker::StopAndDispose"],
            rva["AudioClockTracker::.ctor"],
            rva["Material::SetTextureOffset(int,Vec2)"],
            rva["Material::SetTextureOffsetImpl"],
            rva["Material::set_color"],
            rva["VideoPlayer::set_skipOnDrop"],
            rva["RenderTexture::Release"],
            rva["Material::DisableKeyword(LocalKeyword)"],
            rva["Material::EnableKeyword(LocalKeyword)"],
            rva["Shader::WarmupAllShaders"],
            rva["ShaderVariantCollection::WarmUp"],
            rva["ShaderVariantCollection::WarmUp_Injected"],
            rva["Hub::AddRenderGraph"],
            rva["UniversalRenderer::CreateRenderGraphTexture(desc)"],
            rva["FMOD.System::getDriverInfo"],
            rva["FMOD.System::setSoftwareFormat"],
            rva["FMOD.System::setDriver"],
            rva["FMOD.System::setCallbackRaw"],
        ]
    )

    # --- Bug #1: Inverted !visible boolean in InputManager::Update tail ---
    mode0_bytes = pe.read_bytes(0x4D8F7A, 8)  # test bl,bl (84 db); je +4 (74 04); test eax,eax (85 c0); je +0x6e (74 6e)
    mode2_bytes = pe.read_bytes(0x4D9000, 9)  # test bl,bl (84 db); je +5 (74 05); cmp edx,1 (83 fa 01); je -0x75 (74 8b)
    vis_call = pe.resolve_rel32_branch(0x4D900D, 0xE8)
    lock_jmp = pe.resolve_rel32_branch(0x4D9019, 0xE9)
    lock_call = pe.resolve_rel32_branch(0x4D8F8F, 0xE8) if lock_jmp == 0x4D8F8F else None
    replay_flag_bytes = pe.read_bytes(0x4D8AE9, 4)  # mov BYTE PTR [rax+0x28], 1 (c6 40 28 01)
    bug1_ok = (
        mode0_bytes == bytes.fromhex("84db740485c0746e")
        and mode2_bytes == bytes.fromhex("84db740583fa01748b")
        and vis_call == rva["Cursor::set_visible"]
        and lock_call == rva["Cursor::set_lockState"]
        and replay_flag_bytes == bytes.fromhex("c6402801")
    )
    report["checks"].append(
        {
            "id": "bug1_inverted_cursor_visible",
            "title": "Bug #1: Inverted !visible check in CursorMode.Locked + empty-queue replay",
            "passed": bug1_ok,
            "evidence": {
                "mode0_check_0x4d8f7a": mode0_bytes.hex(),
                "mode2_check_0x4d9000": mode2_bytes.hex(),
                "mode2_set_visible_call": hex(vis_call) if vis_call else None,
                "mode2_set_lockState_call": hex(lock_call) if lock_call else None,
                "empty_queue_set_isReplayed_0x4d8ae9": replay_flag_bytes.hex(),
            },
        }
    )

    # --- Bug #2: Per-packet Physics.SyncTransforms + ScreenPointToRay + RaycastNonAlloc ---
    sync_callers = xrefs[rva["Physics::SyncTransforms"]]
    ray_callers = xrefs[rva["Physics::RaycastNonAlloc"]]
    ray_construct_update = pe.resolve_rel32_branch(0x4D8CDF, 0xE8)
    proc_ray_hits = pe.scan_calls_in_range(
        0x4D72E0, 0x4D7980, {rva["Camera::ScreenPointToRay"]: "Camera::ScreenPointToRay"}
    )
    bug2_ok = (
        sync_callers == [0x4D8CAB]
        and ray_callers == [0x4D8D9D]
        and ray_construct_update == rva["Camera::ScreenPointToRay"]
        and len(proc_ray_hits) == 4
    )
    report["checks"].append(
        {
            "id": "bug2_per_packet_physics_raycast",
            "title": "Bug #2: Per-packet Physics.SyncTransforms & RaycastNonAlloc (sole callers in binary)",
            "passed": bug2_ok,
            "evidence": {
                "Physics::SyncTransforms_global_callers": [hex(x) for x in sync_callers],
                "Physics::RaycastNonAlloc_global_callers": [hex(x) for x in ray_callers],
                "Update_ScreenPointToRay_0x4d8cdf": hex(ray_construct_update) if ray_construct_update else None,
                "ProcessEventOnInputReceiver_ScreenPointToRay_sites": [hex(x[0]) for x in proc_ray_hits],
            },
        }
    )

    # --- Bug #3: Per-packet Display / Screen / Application.platform queries ---
    on_ev_targets = {
        rva["Display::get_main"]: "Display::get_main",
        rva["Display::get_systemWidth"]: "Display::get_systemWidth",
        rva["Display::get_systemHeight"]: "Display::get_systemHeight",
        rva["Screen::get_width"]: "Screen::get_width",
        rva["Screen::get_height"]: "Screen::get_height",
        rva["Application::get_platform"]: "Application::get_platform",
    }
    on_ev_hits = pe.scan_calls_in_range(0x4D65C0, 0x4D72D5, on_ev_targets)
    counts: Dict[str, int] = {}
    for _, name, _ in on_ev_hits:
        counts[name] = counts.get(name, 0) + 1
    osx_ed_check = pe.read_bytes(0x4D6E53, 4)    # test eax,eax (85 c0); je +0x25 (74 25)
    osx_pl_check = pe.read_bytes(0x4D6E77, 5)    # cmp eax,1 (83 f8 01); jne +0x0c (75 0c)
    neg_xmm9_bytes = pe.read_bytes(0x4D6E7C, 12) # movaps xmm9,xmm6; xorps xmm9,[0x182608470]
    store_xmm6_bytes = pe.read_bytes(0x4D6ECC, 5) # movss DWORD PTR [rbx+0x1c], xmm6 (NOT xmm9!)
    sign_mask_u32 = struct.unpack("<I", pe.read_bytes(0x2608470, 4))[0]
    zero_f32 = struct.unpack("<f", pe.read_bytes(0x26093C0, 4))[0]
    dead_osx_scroll_ok = (
        osx_ed_check == bytes.fromhex("85c07425")
        and osx_pl_check == bytes.fromhex("83f801750c")
        and neg_xmm9_bytes == bytes.fromhex("440f28ce440f570de8151302")
        and store_xmm6_bytes == bytes.fromhex("f30f11731c")
        and sign_mask_u32 == 0x80000000
        and zero_f32 == 0.0
    )
    bug3_ok = (
        counts.get("Display::get_main", 0) >= 4
        and counts.get("Display::get_systemWidth", 0) >= 2
        and counts.get("Display::get_systemHeight", 0) >= 2
        and counts.get("Screen::get_width", 0) >= 1
        and counts.get("Screen::get_height", 0) >= 1
        and counts.get("Application::get_platform", 0) >= 2
        and dead_osx_scroll_ok
    )
    report["checks"].append(
        {
            "id": "bug3_on_input_event_metrics_storm",
            "title": "Bug #3: Per-packet Display / Screen / Application.platform queries (+ dead macOS scroll flip)",
            "passed": bug3_ok,
            "evidence": {
                "call_counts_in_OnInputSystemEvent": counts,
                "call_sites": [{hex(r): n} for r, n, _ in on_ev_hits],
                "dead_osx_scroll_check_0x4d6e53_osxEditor0": osx_ed_check.hex(),
                "dead_osx_scroll_check_0x4d6e77_osxPlayer1": osx_pl_check.hex(),
                "dead_osx_scroll_negate_xmm9_0x4d6e7c": neg_xmm9_bytes.hex(),
                "dead_osx_scroll_stores_unnegated_xmm6_0x4d6ecc": store_xmm6_bytes.hex(),
                "rdata_sign_mask_0x2608470": hex(sign_mask_u32),
            },
        }
    )

    # --- Bug #4: RingBuffer capacity 512 & InputEvent 48-byte stride ---
    rb_cap_bytes = pe.read_bytes(0x4D911A, 5)  # mov edx, 0x200 (ba 00 02 00 00)
    stride_bytes = pe.read_bytes(0x4D8B98, 8)  # lea r15,[rax+rax*2] (4c 8d 3c 40); shl r15,4 (49 c1 e7 04)
    bug4_ok = rb_cap_bytes == bytes.fromhex("ba00020000") and stride_bytes == bytes.fromhex("4c8d3c4049c1e704")
    report["checks"].append(
        {
            "id": "bug4_ringbuffer_layout",
            "title": "Bug #4: RingBuffer<InputEvent>(512) & 48-byte InputEvent stride (no menu coalescing)",
            "passed": bug4_ok,
            "evidence": {
                "ctor_capacity_0x4d911a": rb_cap_bytes.hex(),
                "loop_stride48_0x4d8b98": stride_bytes.hex(),
            },
        }
    )

    # --- Bug #5: Per-packet Gameplay cursor Transform & Material writes ---
    ghost_hits = pe.scan_calls_in_range(
        0x676B50,
        0x676CE0,
        {
            rva["Transform::set_localPosition"]: "Transform::set_localPosition",
            rva["Transform::get_position"]: "Transform::get_position",
        },
    )
    sky_hits = pe.scan_calls_in_range(
        0x6740D0,
        0x674EE0,
        {
            rva["Material::SetTextureOffset(int,Vec2)"]: "Material::SetTextureOffset(int,Vec2)",
            rva["Material::SetFloat(int,float)"]: "Material::SetFloat(int,float)",
            rva["Material::set_color"]: "Material::set_color",
        },
    )
    tex_impl_callers = xrefs[rva["Material::SetTextureOffsetImpl"]]
    sky_counts: Dict[str, int] = {}
    for _, n, _ in sky_hits:
        sky_counts[n] = sky_counts.get(n, 0) + 1
    bug5_ok = (
        [r for r, _, _ in ghost_hits] == [0x676C21, 0x676C41, 0x676C76]
        and sky_counts.get("Material::SetTextureOffset(int,Vec2)", 0) == 4
        and sky_counts.get("Material::SetFloat(int,float)", 0) == 4
        and sky_counts.get("Material::set_color", 0) == 2
        and len(tex_impl_callers) == 0
    )
    report["checks"].append(
        {
            "id": "bug5_gameplay_cursor_visual_storm",
            "title": "Bug #5: Per-packet Transform (write->read->write) & Material writes in Gameplay",
            "passed": bug5_ok,
            "evidence": {
                "SetGhostCursorPos_calls": [{hex(r): n} for r, n, _ in ghost_hits],
                "UpdateSkyCursorMat_counts": sky_counts,
                "Material::SetTextureOffsetImpl_global_callers": len(tex_impl_callers),
            },
        }
    )

    # --- Bug #6: GameScene::OnDestroy() leaks 1000 Hz AudioClockTracker thread ---
    ondestroy_blob = pe.read_bytes(0x704540, 0x7047F2 - 0x704540)
    disposed_offsets: List[int] = []
    pos = 0
    while True:
        idx = ondestroy_blob.find(b"\x48\x8b\x8b", pos)
        if idx == -1 or idx + 7 > len(ondestroy_blob):
            break
        disp = struct.unpack_from("<I", ondestroy_blob, idx + 3)[0]
        disposed_offsets.append(disp)
        pos = idx + 3

    stop_callers = xrefs[rva["AudioClockTracker::StopAndDispose"]]
    ctor_callers = xrefs[rva["AudioClockTracker::.ctor"]]
    stop_clear_running = pe.read_bytes(0x43D599, 4)
    stop_mre_set = pe.resolve_rel32_branch(0x43D5AD, 0xE8)
    stop_thread_join = pe.resolve_rel32_branch(0x43D5BD, 0xE8)
    ctor_set_running = pe.read_bytes(0x43D693, 4)
    wait_ms_const = struct.unpack_from("<d", pe.read_bytes(0x2609110, 8), 0)[0]
    worker_from_ms = pe.resolve_rel32_branch(0x43E003, 0xE8)
    worker_mre_wait = pe.resolve_rel32_branch(0x43E01A, 0xE8)
    worker_mre_reset = pe.resolve_rel32_branch(0x43E02A, 0xE8)
    worker_loop_cmp = pe.read_bytes(0x43E02F, 4)

    bug6_ok = (
        disposed_offsets == [0x170, 0x180, 0x178, 0x1A0, 0x190, 0x1B0, 0x1C0]
        and 0x1E8 not in disposed_offsets
        and stop_callers == [0x70960F]
        and ctor_callers == [0x70962C, 0x709949]
        and stop_clear_running == bytes.fromhex("c6412800")
        and stop_mre_set == rva["ManualResetEventSlim::Set"]
        and stop_thread_join == rva["Thread::Join()"]
        and ctor_set_running == bytes.fromhex("c6472801")
        and wait_ms_const == 1.0
        and worker_from_ms == rva["TimeSpan::FromMilliseconds"]
        and worker_mre_wait == rva["ManualResetEventSlim::Wait(TimeSpan)"]
        and worker_mre_reset == rva["ManualResetEventSlim::Reset"]
        and worker_loop_cmp == bytes.fromhex("807d2800")
    )
    report["checks"].append(
        {
            "id": "bug6_audio_clock_thread_leak",
            "title": "Bug #6: GameScene::OnDestroy() omits AudioClockTracker (+0x1e8) 1000 Hz thread stop",
            "passed": bug6_ok,
            "evidence": {
                "OnDestroy_disposed_field_offsets": [hex(x) for x in disposed_offsets],
                "OnDestroy_touches_0x1e8": 0x1E8 in disposed_offsets,
                "StopAndDispose_0x43d590_global_callers": [hex(x) for x in stop_callers],
                "AudioClockTracker_ctor_global_callers": [hex(x) for x in ctor_callers],
                "StopAndDispose_clears_running_0x43d599": stop_clear_running.hex(),
                "WorkerLoop_wait_interval_ms": wait_ms_const,
            },
        }
    )

    # --- Bug #7 (v1.3.0): RenderTexture::Release() without Object::Destroy() ---
    c2d_rt_release = pe.resolve_rel32_branch(0x6AC40A, 0xE8)
    mesh_rt_release = pe.resolve_rel32_branch(0x6AD72B, 0xE8)
    jl_rt_releases = [
        pe.resolve_rel32_branch(0x475902, 0xE8),
        pe.resolve_rel32_branch(0x475937, 0xE8),
        pe.resolve_rel32_branch(0x47596F, 0xE8),
    ]
    c2d_destroy_hits = pe.scan_calls_in_range(
        0x6AC3D2, 0x6AC414, {rva["Object::Destroy(obj)"]: "Object::Destroy"}
    )
    mesh_destroy_hits = pe.scan_calls_in_range(
        0x6AD6F2, 0x6AD739, {rva["Object::Destroy(obj)"]: "Object::Destroy"}
    )
    jl_destroy_hits = pe.scan_calls_in_range(
        0x4758E0, 0x475980, {rva["Object::Destroy(obj)"]: "Object::Destroy"}
    )
    bug7_ok = (
        c2d_rt_release == rva["RenderTexture::Release"]
        and mesh_rt_release == rva["RenderTexture::Release"]
        and all(x == rva["RenderTexture::Release"] for x in jl_rt_releases)
        and len(c2d_destroy_hits) == 0
        and len(mesh_destroy_hits) == 0
        and len(jl_destroy_hits) == 0
    )
    report["checks"].append(
        {
            "id": "bug7_rendertexture_native_leak",
            "title": "Bug #7 (v1.3.0): C2DVideoPlayer / GenericMeshVideoPlayer / JudgementLineMeshEffect Release() RTs without Object.Destroy()",
            "passed": bug7_ok,
            "evidence": {
                "C2DVideoPlayer_OnDestroy_Release_0x6ac40a": hex(c2d_rt_release) if c2d_rt_release else None,
                "GenericMeshVideoPlayer_OnDestroy_Release_0x6ad72b": hex(mesh_rt_release) if mesh_rt_release else None,
                "JudgementLineMeshEffect_OnDisable_3x_Release": [hex(x) if x else None for x in jl_rt_releases],
                "Object_Destroy_calls_in_RT_teardown_blocks": len(c2d_destroy_hits) + len(mesh_destroy_hits) + len(jl_destroy_hits),
            },
        }
    )

    # --- Bug #8 (v1.3.0): Uncapped VideoPlayer RT (0 skipOnDrop callers) & FMOD default 256x3 DSP buffer ---
    skip_drop_callers = xrefs[rva["VideoPlayer::set_skipOnDrop"]]
    c2d_rt_ctor = pe.resolve_rel32_branch(0x6AD22A, 0xE8)
    c2d_set_target = pe.resolve_rel32_branch(0x6AD25F, 0xE8)
    fmod_buf_len_bytes = pe.read_bytes(0x443236, 8)
    fmod_num_buf_bytes = pe.read_bytes(0x44323E, 11)
    fmod_set_dsp_call = pe.resolve_rel32_branch(0x443398, 0xE8)
    bug8_ok = (
        len(skip_drop_callers) == 0
        and c2d_rt_ctor == rva["RenderTexture::.ctor(desc)"]
        and c2d_set_target == rva["VideoPlayer::set_targetTexture"]
        and fmod_buf_len_bytes == bytes.fromhex("c744245000010000")
        and fmod_num_buf_bytes == bytes.fromhex("c784248800000003000000")
        and fmod_set_dsp_call == rva["FMOD.System::setDSPBufferSize"]
    )
    report["checks"].append(
        {
            "id": "bug8_video_rt_and_fmod_dsp",
            "title": "Bug #8 (v1.3.0): Uncapped VideoPlayer RT (0 skipOnDrop callers) & FMOD default 256x3 DSP buffer",
            "passed": bug8_ok,
            "evidence": {
                "VideoPlayer_set_skipOnDrop_global_callers": len(skip_drop_callers),
                "C2DVideoPlayer_rt_ctor_0x6ad22a": hex(c2d_rt_ctor) if c2d_rt_ctor else None,
                "C2DVideoPlayer_set_targetTexture_0x6ad25f": hex(c2d_set_target) if c2d_set_target else None,
                "FMOD_default_dsp_256_bytes_0x443236": fmod_buf_len_bytes.hex(),
                "FMOD_default_numbuf_3_bytes_0x44323e": fmod_num_buf_bytes.hex(),
                "FMOD_setDSPBufferSize_call_0x443398": hex(fmod_set_dsp_call) if fmod_set_dsp_call else None,
            },
        }
    )

    # --- Bug #9 (v1.4.0): All 12 Boss SpecialScene_*.Update() thrash Material.DisableKeyword -> EnableKeyword every frame ---
    special_scene_updates = [
        (0x5FE40C, 0x5FEC9A),
        (0x6050EF, 0x605A43),
        (0x6105DF, 0x6113D1),
        (0x61888F, 0x619494),
        (0x6217BF, 0x6225AD),
        (0x64A60F, 0x64B183),
        (0x64D1CC, 0x64DA24),
        (0x65281F, 0x653342),
        (0x657A4F, 0x658592),
        (0x65E4EF, 0x65F468),
        (0x6677BF, 0x668384),
        (0x67AE0C, 0x67B6E6),
    ]
    dis_kw_callers = xrefs[rva["Material::DisableKeyword(LocalKeyword)"]]
    en_kw_callers = xrefs[rva["Material::EnableKeyword(LocalKeyword)"]]
    ss_dis_counts = [sum(1 for x in dis_kw_callers if lo <= x < hi) for lo, hi in special_scene_updates]
    ss_en_counts = [sum(1 for x in en_kw_callers if lo <= x < hi) for lo, hi in special_scene_updates]
    bug9_ok = (
        len(dis_kw_callers) == 79
        and len(en_kw_callers) == 78
        and sum(ss_dis_counts) == 79
        and sum(ss_en_counts) == 78
        and max(ss_dis_counts) == 11
        and max(ss_en_counts) == 11
    )
    report["checks"].append(
        {
            "id": "bug9_boss_specialscene_keyword_thrash",
            "title": "Bug #9 (v1.4.0): All 12 Boss SpecialScene_*.Update() thrash Material.DisableKeyword -> EnableKeyword every frame",
            "passed": bug9_ok,
            "evidence": {
                "Material_DisableLocalKeyword_global_callers": len(dis_kw_callers),
                "Material_EnableLocalKeyword_global_callers": len(en_kw_callers),
                "per_boss_scene_disable_counts": ss_dis_counts,
                "per_boss_scene_enable_counts": ss_en_counts,
                "max_keyword_transitions_per_frame": max(ss_dis_counts) + max(ss_en_counts),
            },
        }
    )

    # --- Bug #10 (v1.4.0): Zero Shader warmup callers + 15 Hub::AddRenderGraph & 30 Game/Rendering CreateRenderGraphTexture sites ---
    warmup_all_callers = xrefs[rva["Shader::WarmupAllShaders"]]
    svc_warmup_callers = (
        xrefs[rva["ShaderVariantCollection::WarmUp"]]
        + xrefs[rva["ShaderVariantCollection::WarmUp_Injected"]]
    )
    add_rg_callers = xrefs[rva["Hub::AddRenderGraph"]]
    create_rg_game_callers = [
        x for x in xrefs[rva["UniversalRenderer::CreateRenderGraphTexture(desc)"]] if 0x460000 <= x < 0x750000
    ]
    bug10_ok = (
        len(warmup_all_callers) == 0
        and len(svc_warmup_callers) == 0
        and len(add_rg_callers) == 15
        and len(create_rg_game_callers) == 30
    )
    report["checks"].append(
        {
            "id": "bug10_zero_shader_warmup_and_boss_rendergraph",
            "title": "Bug #10 (v1.4.0): Zero Shader warmup callers + 15 custom RenderGraph passes / 30 Game/Rendering RG textures",
            "passed": bug10_ok,
            "evidence": {
                "Shader_WarmupAllShaders_callers": len(warmup_all_callers),
                "ShaderVariantCollection_WarmUp_callers": len(svc_warmup_callers),
                "Hub_AddRenderGraph_callers": len(add_rg_callers),
                "CreateRenderGraphTexture_game_and_rendering_callers": len(create_rg_game_callers),
            },
        }
    )

    # --- Bug #11 (v1.4.2): FMOD.System.getDriverInfo sample rate passed unclamped (>192 kHz) ---
    fmod_driver_info_callers = xrefs[rva["FMOD.System::getDriverInfo"]]
    fmod_sw_fmt_callers = xrefs[rva["FMOD.System::setSoftwareFormat"]]
    fmod_init_get_driver = pe.resolve_rel32_branch(0x442EEC, 0xE8)
    fmod_init_set_sw_fmt = pe.resolve_rel32_branch(0x442F8B, 0xE8)
    fmod_clock_load_bytes = pe.read_bytes(0x442F08, 6)
    fmod_sw_load_bytes = pe.read_bytes(0x442F85, 6)
    fmod_init_slice = pe.read_bytes(0x442EEC, 0x442F90 - 0x442EEC)
    has_192k_clamp_const = struct.pack("<I", 192000) in fmod_init_slice
    bug11_ok = (
        fmod_init_get_driver == rva["FMOD.System::getDriverInfo"]
        and fmod_init_set_sw_fmt == rva["FMOD.System::setSoftwareFormat"]
        and fmod_sw_fmt_callers == [0x442F8B]
        and fmod_clock_load_bytes == bytes.fromhex("8b99c8000000")
        and fmod_sw_load_bytes == bytes.fromhex("8b92c8000000")
        and not has_192k_clamp_const
    )
    report["checks"].append(
        {
            "id": "bug11_fmod_unclamped_high_sample_rate",
            "title": "Bug #11 (v1.4.2): FMOD.System.getDriverInfo rate passed unclamped (>192 kHz) to audio clock & setSoftwareFormat",
            "passed": bug11_ok,
            "evidence": {
                "FMOD_getDriverInfo_callers": [hex(x) for x in fmod_driver_info_callers],
                "FMOD_setSoftwareFormat_callers": [hex(x) for x in fmod_sw_fmt_callers],
                "clock_rate_load_0x442f08": fmod_clock_load_bytes.hex(),
                "sw_format_rate_load_0x442f85": fmod_sw_load_bytes.hex(),
                "has_192000_clamp_constant_between_calls": has_192k_clamp_const,
            },
        }
    )

    # --- Bug #12 (v1.5.0): FMOD device events swallowed + single setDriver caller + Settings UI PlayerPrefs desync ---
    fmod_set_driver_callers = xrefs[rva["FMOD.System::setDriver"]]
    fmod_set_cb_callers = xrefs[rva["FMOD.System::setCallbackRaw"]]
    cb_mask_bytes = pe.read_bytes(0x443848, 6)
    cb_reg_target = pe.resolve_rel32_branch(0x443851, 0xE8)
    mga_test_kind1 = pe.read_bytes(0x43FD97, 4)
    mga_set_dirty = pe.read_bytes(0x43FE75, 4)
    ik_get_string = pe.resolve_rel32_branch(0x6C3DA0, 0xE8)
    ik_str_neq = pe.resolve_rel32_branch(0x6C3DAE, 0xE8)
    ik_skip_branch = pe.read_bytes(0x6C3DB3, 4)
    bug12_ok = (
        fmod_set_driver_callers == [0x442E6A]
        and cb_mask_bytes == bytes.fromhex("41b863200000")
        and cb_reg_target == rva["FMOD.System::setCallbackRaw"]
        and 0x443851 in fmod_set_cb_callers
        and mga_test_kind1 == bytes.fromhex("f604cf01")
        and mga_set_dirty == bytes.fromhex("c6414001")
        and ik_get_string == rva["PlayerPrefs::GetString"]
        and ik_str_neq == rva["String::op_Inequality"]
        and ik_skip_branch == bytes.fromhex("84c07474")
    )
    report["checks"].append(
        {
            "id": "bug12_fmod_device_events_swallowed_and_ui_desync",
            "title": "Bug #12 (v1.5.0): FMOD device events (0x2003) swallowed in _MGA (only sets _devicesDirty), single setDriver caller, Settings UI short-circuits on PlayerPrefs",
            "passed": bug12_ok,
            "evidence": {
                "FMOD_setDriver_callers": [hex(x) for x in fmod_set_driver_callers],
                "FMOD_setCallbackRaw_callers": [hex(x) for x in fmod_set_cb_callers],
                "lGA_callback_mask_0x443848": cb_mask_bytes.hex(),
                "MGA_event_kind1_test_0x43fd97": mga_test_kind1.hex(),
                "MGA_only_sets_devicesDirty_0x43fe75": mga_set_dirty.hex(),
                "dropdown_click_short_circuit_0x6c3db3": ik_skip_branch.hex(),
            },
        }
    )

    report["all_passed"] = all(c["passed"] for c in report["checks"])
    return report


def verify_v150(pe: PE64Image) -> Dict:
    rva = RVA_V150
    report = _base_report(
        pe,
        profile="v1.5.0",
        build_label="v1.5.0 / BuildID 27464125 (Unity 6000.6.12f1, metadata v108)",
        expected_sha=EXPECTED_SHA256_V150,
    )

    xrefs = pe.scan_e8_callers(
        [
            rva["Physics::SyncTransforms"],
            rva["Physics::RaycastNonAlloc"],
            rva["AudioClockTracker::StopAndDispose"],
            rva["AudioClockTracker::.ctor"],
            rva["Material::SetTextureOffset(int,Vec2)"],
            rva["Material::set_color"],
            rva["VideoPlayer::set_skipOnDrop"],
            rva["RenderTexture::Release"],
            rva["Material::DisableKeyword(LocalKeyword)"],
            rva["Material::EnableKeyword(LocalKeyword)"],
            rva["Shader::WarmupAllShaders"],
            rva["ShaderVariantCollection::WarmUp"],
            rva["Hub::AddRenderGraph"],
            rva["UniversalRenderer::CreateRenderGraphTexture(desc)"],
            rva["FMOD.System::getDriverInfo"],
            rva["FMOD.System::setSoftwareFormat"],
            rva["FMOD.System::setDriver"],
            rva["FMOD.System::setCallbackRaw"],
        ]
    )

    # --- Bug #1: Inverted !visible boolean in InputManager::Update (0x404c80) ---
    mode0_bytes = pe.read_bytes(0x404FF1, 9)   # test sil,sil (40 84 f6); je +0x20 (74 20); test edi,edi (85 ff); jne +0x1c (75 1c)
    mode2_bytes = pe.read_bytes(0x4050A7, 10)  # test sil,sil (40 84 f6); je +5 (74 05); cmp edi,1 (83 ff 01); je +0x16 (74 16)
    vis_call = pe.resolve_rel32_branch(0x4050B5, 0xE8)
    lock_call = pe.resolve_rel32_branch(0x4050C1, 0xE8)
    replay_flag_bytes = pe.read_bytes(0x404F33, 4)  # mov BYTE PTR [rdx+0x28], 1 (c6 42 28 01)
    bug1_ok = (
        mode0_bytes == bytes.fromhex("4084f6742085ff751c")
        and mode2_bytes == bytes.fromhex("4084f6740583ff017416")
        and vis_call == rva["Cursor::set_visible"]
        and lock_call == rva["Cursor::set_lockState"]
        and replay_flag_bytes == bytes.fromhex("c6422801")
    )
    report["checks"].append(
        {
            "id": "bug1_inverted_cursor_visible",
            "title": "Bug #1: Inverted !visible check in CursorMode.Locked + empty-queue replay (STILL UNFIXED in v1.5.0)",
            "passed": bug1_ok,
            "evidence": {
                "mode0_check_0x404ff1": mode0_bytes.hex(),
                "mode2_check_0x4050a7": mode2_bytes.hex(),
                "mode2_set_visible_call_0x4050b5": hex(vis_call) if vis_call else None,
                "mode2_set_lockState_call_0x4050c1": hex(lock_call) if lock_call else None,
                "empty_queue_set_isReplayed_0x404f33": replay_flag_bytes.hex(),
            },
        }
    )

    # --- Bug #2: Per-packet Physics.SyncTransforms + ScreenPointToRay + RaycastNonAlloc ---
    sync_callers = xrefs[rva["Physics::SyncTransforms"]]
    ray_callers = xrefs[rva["Physics::RaycastNonAlloc"]]
    ray_construct_update = pe.resolve_rel32_branch(0x405555, 0xE8)
    proc_ray_hits = pe.scan_calls_in_range(
        0x403330, 0x403C00, {rva["Camera::ScreenPointToRay"]: "Camera::ScreenPointToRay"}
    )
    bug2_ok = (
        sync_callers == [0x405511]
        and ray_callers == [0x405643]
        and ray_construct_update == rva["Camera::ScreenPointToRay"]
        and len(proc_ray_hits) == 4
    )
    report["checks"].append(
        {
            "id": "bug2_per_packet_physics_raycast",
            "title": "Bug #2: Per-packet Physics.SyncTransforms & RaycastNonAlloc (STILL UNFIXED in v1.5.0)",
            "passed": bug2_ok,
            "evidence": {
                "Physics::SyncTransforms_global_callers": [hex(x) for x in sync_callers],
                "Physics::RaycastNonAlloc_global_callers": [hex(x) for x in ray_callers],
                "Update_ScreenPointToRay_0x405555": hex(ray_construct_update) if ray_construct_update else None,
                "ProcessEventOnInputReceiver_ScreenPointToRay_sites": [hex(x[0]) for x in proc_ray_hits],
            },
        }
    )

    # --- Bug #3: Per-packet Display / Screen / Application.platform queries (+ dead macOS scroll flip) ---
    on_ev_targets = {
        rva["Display::get_systemWidth"]: "Display::get_systemWidth",
        rva["Display::get_systemHeight"]: "Display::get_systemHeight",
        rva["Screen::get_width"]: "Screen::get_width",
        rva["Screen::get_height"]: "Screen::get_height",
        rva["Application::get_platform"]: "Application::get_platform",
    }
    on_ev_hits = pe.scan_calls_in_range(0x4024C0, 0x40332B, on_ev_targets)
    counts: Dict[str, int] = {}
    for _, name, _ in on_ev_hits:
        counts[name] = counts.get(name, 0) + 1
    osx_ed_check = pe.read_bytes(0x402DE5, 4)    # test eax,eax (85 c0); je +0x0f (74 0f)
    osx_pl_check = pe.read_bytes(0x402DF3, 5)    # cmp eax,1 (83 f8 01); jne +0x0a (75 0a)
    neg_xmm6_bytes = pe.read_bytes(0x402DF8, 10) # movaps xmm6,xmm7; xorps xmm6,[0x1822b4460]
    store_xmm7_bytes = pe.read_bytes(0x402E56, 5) # movss DWORD PTR [rbx+0x1c], xmm7 (NOT xmm6!)
    sign_mask_u32 = struct.unpack("<I", pe.read_bytes(0x22B4460, 4))[0]
    zero_f32 = struct.unpack("<f", pe.read_bytes(0x22B53F0, 4))[0]
    dead_osx_scroll_ok = (
        osx_ed_check == bytes.fromhex("85c0740f")
        and osx_pl_check == bytes.fromhex("83f801750a")
        and neg_xmm6_bytes == bytes.fromhex("0f28f70f57355e16eb01")
        and store_xmm7_bytes == bytes.fromhex("f30f117b1c")
        and sign_mask_u32 == 0x80000000
        and zero_f32 == 0.0
    )
    bug3_ok = (
        counts.get("Display::get_systemWidth", 0) >= 2
        and counts.get("Display::get_systemHeight", 0) >= 2
        and counts.get("Screen::get_width", 0) >= 1
        and counts.get("Screen::get_height", 0) >= 1
        and counts.get("Application::get_platform", 0) >= 2
        and dead_osx_scroll_ok
    )
    report["checks"].append(
        {
            "id": "bug3_on_input_event_metrics_storm",
            "title": "Bug #3: Per-packet Display / Screen / Application.platform queries + dead macOS scroll flip (STILL UNFIXED in v1.5.0)",
            "passed": bug3_ok,
            "evidence": {
                "call_counts_in_OnInputSystemEvent": counts,
                "dead_osx_scroll_check_0x402de5_osxEditor0": osx_ed_check.hex(),
                "dead_osx_scroll_check_0x402df3_osxPlayer1": osx_pl_check.hex(),
                "dead_osx_scroll_negate_xmm6_0x402df8": neg_xmm6_bytes.hex(),
                "dead_osx_scroll_stores_unnegated_xmm7_0x402e56": store_xmm7_bytes.hex(),
                "rdata_sign_mask_0x22b4460": hex(sign_mask_u32),
            },
        }
    )

    # --- Bug #4: RingBuffer capacity 512 & MousePosition coalescing (FIXED in official v1.5.0!) ---
    rb_cap_bytes = pe.read_bytes(0x405C3A, 5)    # mov edx, 0x200 (ba 00 02 00 00)
    # 0x405205: cmp esi, 6; jne +0x112 (83 fe 06 0f 85 12 01 00 00) -> official MousePosition coalescing loop!
    # 0x4052db: addss xmm8,[r14+rcx*8+0x20]; addss xmm7,[r14+rcx*8+0x24]
    coalesce_cmp = pe.read_bytes(0x405205, 9)
    coalesce_addss = pe.read_bytes(0x4052DB, 14)
    bug4_fixed = (
        rb_cap_bytes == bytes.fromhex("ba00020000")
        and coalesce_cmp == bytes.fromhex("83fe060f8512010000")
        and coalesce_addss == bytes.fromhex("f3450f5844ce20f3410f587cce24")
    )
    report["checks"].append(
        {
            "id": "bug4_ringbuffer_layout",
            "title": "Bug #4: Consecutive MousePosition coalescing in InputManager.Update (FIXED BY OFFICIAL v1.5.0; also mitigates #2/#5 burst)",
            "passed": bug4_fixed,
            "evidence": {
                "ctor_capacity_0x405c3a": rb_cap_bytes.hex(),
                "coalesce_cmp_type6_0x405205": coalesce_cmp.hex(),
                "coalesce_delta_addss_0x4052db": coalesce_addss.hex(),
            },
        }
    )

    # --- Bug #5: Per-packet Gameplay cursor Transform & Material writes ---
    ghost_hits = pe.scan_calls_in_range(
        0x598A80,
        0x598C40,
        {
            rva["Transform::set_localPosition"]: "Transform::set_localPosition",
            rva["Transform::get_position"]: "Transform::get_position",
        },
    )
    sky_hits = pe.scan_calls_in_range(
        0x5959D0,
        0x596800,
        {
            rva["Material::SetTextureOffset(int,Vec2)"]: "Material::SetTextureOffset(int,Vec2)",
            rva["Material::SetFloat(int,float)"]: "Material::SetFloat(int,float)",
            rva["Material::set_color"]: "Material::set_color",
        },
    )
    sky_counts: Dict[str, int] = {}
    for _, n, _ in sky_hits:
        sky_counts[n] = sky_counts.get(n, 0) + 1
    bug5_ok = (
        [r for r, _, _ in ghost_hits] == [0x598B51, 0x598B71, 0x598BA6]
        and sky_counts.get("Material::SetTextureOffset(int,Vec2)", 0) == 4
        and sky_counts.get("Material::SetFloat(int,float)", 0) == 4
        and sky_counts.get("Material::set_color", 0) == 2
    )
    report["checks"].append(
        {
            "id": "bug5_gameplay_cursor_visual_storm",
            "title": "Bug #5: Per-packet Transform (write->read->write) & Material writes in Gameplay (STILL UNFIXED in v1.5.0)",
            "passed": bug5_ok,
            "evidence": {
                "SetGhostCursorPos_calls": [{hex(r): n} for r, n, _ in ghost_hits],
                "UpdateSkyCursorMat_counts": sky_counts,
            },
        }
    )

    # --- Bug #6: GameScene::OnDestroy() leaks 1000 Hz AudioClockTracker thread ---
    ondestroy_blob = pe.read_bytes(0x67B640, 0x67B8F8 - 0x67B640)
    disposed_offsets: List[int] = []
    pos = 0
    while True:
        idx = ondestroy_blob.find(b"\x48\x8b\x8b", pos)
        if idx == -1 or idx + 7 > len(ondestroy_blob):
            break
        disp = struct.unpack_from("<I", ondestroy_blob, idx + 3)[0]
        disposed_offsets.append(disp)
        pos = idx + 3

    stop_callers = xrefs[rva["AudioClockTracker::StopAndDispose"]]
    ctor_callers = xrefs[rva["AudioClockTracker::.ctor"]]
    stop_clear_running = pe.read_bytes(0x369D39, 4)  # mov BYTE PTR [rcx+0x28], 0
    stop_mre_set = pe.resolve_rel32_branch(0x369D4D, 0xE8)
    stop_thread_join = pe.resolve_rel32_branch(0x369D5D, 0xE8)
    ctor_set_running = pe.read_bytes(0x36A1C7, 4)    # mov BYTE PTR [rdi+0x28], 1
    wait_ms_const = struct.unpack_from("<d", pe.read_bytes(0x22B5100, 8), 0)[0]
    worker_from_ms = pe.resolve_rel32_branch(0x36A96B, 0xE8)
    worker_mre_wait = pe.resolve_rel32_branch(0x36A97E, 0xE8)
    worker_mre_reset = pe.resolve_rel32_branch(0x36A98E, 0xE8)
    worker_loop_cmp = pe.read_bytes(0x36A993, 5)     # cmp BYTE PTR [r13+0x28], 0 (41 80 7d 28 00)

    bug6_ok = (
        disposed_offsets == [0x170, 0x180, 0x178, 0x1A0, 0x190, 0x1B0, 0x1C0]
        and 0x1E8 not in disposed_offsets
        and stop_callers == [0x67DA2F]
        and ctor_callers == [0x67DA4C, 0x680439]
        and stop_clear_running == bytes.fromhex("c6412800")
        and stop_mre_set == rva["ManualResetEventSlim::Set"]
        and stop_thread_join == rva["Thread::Join()"]
        and ctor_set_running == bytes.fromhex("c6472801")
        and wait_ms_const == 1.0
        and worker_from_ms == rva["TimeSpan::FromMilliseconds"]
        and worker_mre_wait == rva["ManualResetEventSlim::Wait(TimeSpan)"]
        and worker_mre_reset == rva["ManualResetEventSlim::Reset"]
        and worker_loop_cmp == bytes.fromhex("41807d2800")
    )
    report["checks"].append(
        {
            "id": "bug6_audio_clock_thread_leak",
            "title": "Bug #6: GameScene::OnDestroy() omits AudioClockTracker (+0x1e8) 1000 Hz thread stop (STILL UNFIXED in v1.5.0)",
            "passed": bug6_ok,
            "evidence": {
                "OnDestroy_disposed_field_offsets": [hex(x) for x in disposed_offsets],
                "OnDestroy_touches_0x1e8": 0x1E8 in disposed_offsets,
                "StopAndDispose_0x369d30_global_callers": [hex(x) for x in stop_callers],
                "AudioClockTracker_ctor_global_callers": [hex(x) for x in ctor_callers],
                "StopAndDispose_clears_running_0x369d39": stop_clear_running.hex(),
                "WorkerLoop_wait_interval_ms": wait_ms_const,
            },
        }
    )

    # --- Bug #7: RenderTexture::Release() without Object::Destroy() ---
    c2d_rt_release = pe.resolve_rel32_branch(0x5B4950, 0xE8)
    mesh_rt_release = pe.resolve_rel32_branch(0x5B5B91, 0xE8)
    jl_rt_releases = [
        pe.resolve_rel32_branch(0x39A982, 0xE8),
        pe.resolve_rel32_branch(0x39A9B7, 0xE8),
        pe.resolve_rel32_branch(0x39A9EF, 0xE8),
    ]
    c2d_destroy_hits = pe.scan_calls_in_range(
        0x5B4910, 0x5B4960, {rva["Object::Destroy(obj)"]: "Object::Destroy"}
    )
    mesh_destroy_hits = pe.scan_calls_in_range(
        0x5B5B50, 0x5B5BA0, {rva["Object::Destroy(obj)"]: "Object::Destroy"}
    )
    jl_destroy_hits = pe.scan_calls_in_range(
        0x39A960, 0x39AA00, {rva["Object::Destroy(obj)"]: "Object::Destroy"}
    )
    bug7_ok = (
        c2d_rt_release == rva["RenderTexture::Release"]
        and mesh_rt_release == rva["RenderTexture::Release"]
        and all(x == rva["RenderTexture::Release"] for x in jl_rt_releases)
        and len(c2d_destroy_hits) == 0
        and len(mesh_destroy_hits) == 0
        and len(jl_destroy_hits) == 0
    )
    report["checks"].append(
        {
            "id": "bug7_rendertexture_native_leak",
            "title": "Bug #7: C2DVideoPlayer / GenericMeshVideoPlayer / JudgementLineMeshEffect Release() RTs without Object.Destroy() (STILL UNFIXED in v1.5.0)",
            "passed": bug7_ok,
            "evidence": {
                "C2DVideoPlayer_OnDestroy_Release_0x5b4950": hex(c2d_rt_release) if c2d_rt_release else None,
                "GenericMeshVideoPlayer_OnDestroy_Release_0x5b5b91": hex(mesh_rt_release) if mesh_rt_release else None,
                "JudgementLineMeshEffect_OnDisable_3x_Release": [hex(x) if x else None for x in jl_rt_releases],
                "Object_Destroy_calls_in_RT_teardown_blocks": len(c2d_destroy_hits) + len(mesh_destroy_hits) + len(jl_destroy_hits),
            },
        }
    )

    # --- Bug #8: Uncapped VideoPlayer RT (0 skipOnDrop callers) & FMOD default 256x3 DSP buffer ---
    skip_drop_callers = xrefs[rva["VideoPlayer::set_skipOnDrop"]]
    c2d_rt_ctor = pe.resolve_rel32_branch(0x5B56D5, 0xE8)
    c2d_set_target = pe.resolve_rel32_branch(0x5B5702, 0xE8)
    fmod_buf_len_bytes = pe.read_bytes(0x36E9CB, 11)  # mov DWORD PTR [rsp+0x80], 0x100
    fmod_num_buf_bytes = pe.read_bytes(0x36E9D6, 11)  # mov DWORD PTR [rsp+0x84], 0x3
    fmod_set_dsp_call = pe.resolve_rel32_branch(0x36EAB0, 0xE8)
    bug8_ok = (
        len(skip_drop_callers) == 0
        and c2d_rt_ctor == rva["RenderTexture::.ctor(desc)"]
        and c2d_set_target == rva["VideoPlayer::set_targetTexture"]
        and fmod_buf_len_bytes == bytes.fromhex("c784248000000000010000")
        and fmod_num_buf_bytes == bytes.fromhex("c784248400000003000000")
        and fmod_set_dsp_call == rva["FMOD.System::setDSPBufferSize"]
    )
    report["checks"].append(
        {
            "id": "bug8_video_rt_and_fmod_dsp",
            "title": "Bug #8: Uncapped VideoPlayer RT (0 skipOnDrop callers) & FMOD default 256x3 DSP buffer (STILL UNFIXED in v1.5.0)",
            "passed": bug8_ok,
            "evidence": {
                "VideoPlayer_set_skipOnDrop_global_callers": len(skip_drop_callers),
                "C2DVideoPlayer_rt_ctor_0x5b56d5": hex(c2d_rt_ctor) if c2d_rt_ctor else None,
                "C2DVideoPlayer_set_targetTexture_0x5b5702": hex(c2d_set_target) if c2d_set_target else None,
                "FMOD_default_dsp_256_bytes_0x36e9cb": fmod_buf_len_bytes.hex(),
                "FMOD_default_numbuf_3_bytes_0x36e9d6": fmod_num_buf_bytes.hex(),
                "FMOD_setDSPBufferSize_call_0x36eab0": hex(fmod_set_dsp_call) if fmod_set_dsp_call else None,
            },
        }
    )

    # --- Bug #9: All 12 Boss SpecialScene_*.Update() thrash Material.DisableKeyword -> EnableKeyword every frame ---
    special_scene_updates = [
        (0x52AFD0, 0x52B630),
        (0x531700, 0x531C00),
        (0x53CFD0, 0x53DA90),
        (0x541230, 0x541B00),
        (0x54CEB0, 0x54D980),
        (0x568F70, 0x569750),
        (0x56D0A0, 0x56D870),
        (0x576AF0, 0x576F80),
        (0x57B2B0, 0x57BA60),
        (0x583D60, 0x584820),
        (0x5862F0, 0x586B00),
        (0x5A1310, 0x5A1890),
    ]
    dis_kw_callers = xrefs[rva["Material::DisableKeyword(LocalKeyword)"]]
    en_kw_callers = xrefs[rva["Material::EnableKeyword(LocalKeyword)"]]
    ss_dis_counts = [sum(1 for x in dis_kw_callers if lo <= x < hi) for lo, hi in special_scene_updates]
    ss_en_counts = [sum(1 for x in en_kw_callers if lo <= x < hi) for lo, hi in special_scene_updates]
    bug9_ok = (
        len(dis_kw_callers) == 79
        and len(en_kw_callers) == 78
        and sum(ss_dis_counts) == 79
        and sum(ss_en_counts) == 78
        and max(ss_dis_counts) == 11
        and max(ss_en_counts) == 11
    )
    report["checks"].append(
        {
            "id": "bug9_boss_specialscene_keyword_thrash",
            "title": "Bug #9: All 12 Boss SpecialScene_*.Update() thrash Material.DisableKeyword -> EnableKeyword every frame (STILL UNFIXED in v1.5.0)",
            "passed": bug9_ok,
            "evidence": {
                "Material_DisableLocalKeyword_global_callers": len(dis_kw_callers),
                "Material_EnableLocalKeyword_global_callers": len(en_kw_callers),
                "per_boss_scene_disable_counts": ss_dis_counts,
                "per_boss_scene_enable_counts": ss_en_counts,
                "max_keyword_transitions_per_frame": max(ss_dis_counts) + max(ss_en_counts),
            },
        }
    )

    # --- Bug #10: Zero Shader warmup callers + 15 Hub::AddRenderGraph & 30 Game/Rendering CreateRenderGraphTexture sites ---
    warmup_all_callers = xrefs[rva["Shader::WarmupAllShaders"]]
    svc_warmup_callers = xrefs[rva["ShaderVariantCollection::WarmUp"]]
    add_rg_callers = xrefs[rva["Hub::AddRenderGraph"]]
    create_rg_game_callers = [
        x for x in xrefs[rva["UniversalRenderer::CreateRenderGraphTexture(desc)"]] if 0x380000 <= x < 0x700000
    ]
    bug10_ok = (
        len(warmup_all_callers) == 0
        and len(svc_warmup_callers) == 0
        and len(add_rg_callers) == 15
        and len(create_rg_game_callers) == 30
    )
    report["checks"].append(
        {
            "id": "bug10_zero_shader_warmup_and_boss_rendergraph",
            "title": "Bug #10: Zero Shader warmup callers + 15 custom RenderGraph passes / 30 Game/Rendering RG textures (STILL UNFIXED in v1.5.0)",
            "passed": bug10_ok,
            "evidence": {
                "Shader_WarmupAllShaders_callers": len(warmup_all_callers),
                "ShaderVariantCollection_WarmUp_callers": len(svc_warmup_callers),
                "Hub_AddRenderGraph_callers": len(add_rg_callers),
                "CreateRenderGraphTexture_game_and_rendering_callers": len(create_rg_game_callers),
            },
        }
    )

    # --- Bug #11: FMOD.System.getDriverInfo sample rate passed unclamped (>192 kHz) ---
    fmod_driver_info_callers = xrefs[rva["FMOD.System::getDriverInfo"]]
    fmod_sw_fmt_callers = xrefs[rva["FMOD.System::setSoftwareFormat"]]
    fmod_init_get_driver = pe.resolve_rel32_branch(0x36E6A2, 0xE8)
    fmod_init_set_sw_fmt = pe.resolve_rel32_branch(0x36E740, 0xE8)
    # 0x36E6BE: movd xmm6, DWORD PTR [rcx+0xc8] (66 0f 6e b1 c8 00 00 00)
    # 0x36E73A: mov edx, DWORD PTR [rdx+0xc8]   (8b 92 c8 00 00 00)
    fmod_clock_load_bytes = pe.read_bytes(0x36E6BE, 8)
    fmod_sw_load_bytes = pe.read_bytes(0x36E73A, 6)
    fmod_init_slice = pe.read_bytes(0x36E6A2, 0x36E745 - 0x36E6A2)
    has_192k_clamp_const = struct.pack("<I", 192000) in fmod_init_slice
    bug11_ok = (
        fmod_init_get_driver == rva["FMOD.System::getDriverInfo"]
        and fmod_init_set_sw_fmt == rva["FMOD.System::setSoftwareFormat"]
        and fmod_sw_fmt_callers == [0x36E740]
        and fmod_clock_load_bytes == bytes.fromhex("660f6eb1c8000000")
        and fmod_sw_load_bytes == bytes.fromhex("8b92c8000000")
        and not has_192k_clamp_const
    )
    report["checks"].append(
        {
            "id": "bug11_fmod_unclamped_high_sample_rate",
            "title": "Bug #11: FMOD.System.getDriverInfo rate passed unclamped (>192 kHz) to audio clock & setSoftwareFormat (STILL UNFIXED in v1.5.0)",
            "passed": bug11_ok,
            "evidence": {
                "FMOD_getDriverInfo_callers": [hex(x) for x in fmod_driver_info_callers],
                "FMOD_setSoftwareFormat_callers": [hex(x) for x in fmod_sw_fmt_callers],
                "clock_rate_load_0x36e6be": fmod_clock_load_bytes.hex(),
                "sw_format_rate_load_0x36e73a": fmod_sw_load_bytes.hex(),
                "has_192000_clamp_constant_between_calls": has_192k_clamp_const,
            },
        }
    )

    # --- Bug #12: FMOD device events swallowed + single setDriver caller + BOTH old & NEW LayerCanvas Settings UI short-circuit on PlayerPrefs ---
    fmod_set_driver_callers = xrefs[rva["FMOD.System::setDriver"]]
    fmod_set_cb_callers = xrefs[rva["FMOD.System::setCallbackRaw"]]
    cb_mask_bytes = pe.read_bytes(0x36EECE, 6)    # mov r8d, 0x2063 (41 b8 63 20 00 00)
    cb_reg_target = pe.resolve_rel32_branch(0x36EED7, 0xE8)
    dta_test_kind1 = pe.read_bytes(0x36BD88, 5)   # test byte ptr [r14+8*rcx], 1 (41 f6 04 ce 01)
    dta_set_dirty = pe.read_bytes(0x36BE7A, 4)    # mov byte ptr [rcx+0x40], 1 (c6 41 40 01)
    # Legacy dropdown handler (_UE::_WDA)
    old_ui_get_str = pe.resolve_rel32_branch(0x5C9634, 0xE8)
    old_ui_str_neq = pe.resolve_rel32_branch(0x5C9642, 0xE8)
    old_ui_skip = pe.read_bytes(0x5C9647, 4)      # test al, al; je +0x5f (84 c0 74 5f)
    # Brand-new v1.5.0 LayerCanvasSettingsAudioPanel::_oJA (copy-pasted the exact same bug!)
    new_ui_get_str = pe.resolve_rel32_branch(0x5F2E98, 0xE8)
    new_ui_str_neq = pe.resolve_rel32_branch(0x5F2EA6, 0xE8)
    new_ui_skip = pe.read_bytes(0x5F2EAB, 4)      # test al, al; je +0x49 (84 c0 74 49)
    bug12_ok = (
        fmod_set_driver_callers == [0x36E633]
        and cb_mask_bytes == bytes.fromhex("41b863200000")
        and cb_reg_target == rva["FMOD.System::setCallbackRaw"]
        and 0x36EED7 in fmod_set_cb_callers
        and dta_test_kind1 == bytes.fromhex("41f604ce01")
        and dta_set_dirty == bytes.fromhex("c6414001")
        and old_ui_get_str == rva["PlayerPrefs::GetString"]
        and old_ui_str_neq == rva["String::op_Inequality"]
        and old_ui_skip == bytes.fromhex("84c0745f")
        and new_ui_get_str == rva["PlayerPrefs::GetString"]
        and new_ui_str_neq == rva["String::op_Inequality"]
        and new_ui_skip == bytes.fromhex("84c07449")
    )
    report["checks"].append(
        {
            "id": "bug12_fmod_device_events_swallowed_and_ui_desync",
            "title": "Bug #12: FMOD device events (0x2003) swallowed in _DtA, single setDriver caller, BOTH legacy & new LayerCanvas Settings UI short-circuit on PlayerPrefs (STILL UNFIXED in v1.5.0)",
            "passed": bug12_ok,
            "evidence": {
                "FMOD_setDriver_callers": [hex(x) for x in fmod_set_driver_callers],
                "FMOD_setCallbackRaw_callers": [hex(x) for x in fmod_set_cb_callers],
                "callback_mask_0x36eece": cb_mask_bytes.hex(),
                "DtA_event_kind1_test_0x36bd88": dta_test_kind1.hex(),
                "DtA_only_sets_devicesDirty_0x36be7a": dta_set_dirty.hex(),
                "legacy_ui_short_circuit_0x5c9647": old_ui_skip.hex(),
                "new_LayerCanvas_ui_short_circuit_0x5f2eab": new_ui_skip.hex(),
            },
        }
    )

    report["all_passed"] = all(c["passed"] for c in report["checks"])
    return report


def verify_v150b(pe: PE64Image) -> Dict:
    rva = RVA_V150B
    report: Dict = {
        "profile": "v1.5.0b",
        "build_label": "v1.5.0b / BuildID 27494335 (Unity 6000.6.12f1, metadata v108)",
        "file_size": pe.size,
        "sha256": pe.sha256,
        "sha256_match": pe.sha256 == EXPECTED_SHA256_V150B,
        "image_base": hex(pe.image_base),
        "checks": [],
    }

    if not report["sha256_match"]:
        report["warning"] = (
            "SHA-256 differs from verified v1.5.0b / BuildID 27494335 (Unity 6000.6.12f1, metadata v108). "
            "Fixed-RVA checks below may fail if the game was updated."
        )

    xrefs = pe.scan_e8_callers(
        [
            rva["Physics::SyncTransforms"],
            rva["Physics::RaycastNonAlloc"],
            rva["AudioClockTracker::StopAndDispose"],
            rva["AudioClockTracker::.ctor"],
            rva["VideoPlayer::set_skipOnDrop"],
            rva["Material::DisableKeyword(LocalKeyword)"],
            rva["Material::EnableKeyword(LocalKeyword)"],
            rva["Shader::WarmupAllShaders"],
            rva["ShaderVariantCollection::WarmUp"],
            rva["Hub::AddRenderGraph"],
            rva["UniversalRenderer::CreateRenderGraphTexture(desc)"],
            rva["FMOD.System::getDriverInfo"],
            rva["FMOD.System::setSoftwareFormat"],
            rva["FMOD.System::setDriver"],
            rva["FMOD.System::setCallbackRaw"],
            rva["FMOD.System::update"],
            rva["BackgroundDiamond::_M"],
            rva["JudgementLineMeshEffect::_V"],
        ]
    )

    # --- Bug #1: Inverted !visible check in CursorMode.Locked + empty-queue replay ---
    mode0_bytes = pe.read_bytes(0x405131, 9)
    mode2_bytes = pe.read_bytes(0x4051E7, 10)
    vis_call = pe.resolve_rel32_branch(0x4051F5, 0xE8)
    lock_call = pe.resolve_rel32_branch(0x405201, 0xE8)
    replay_flag_bytes = pe.read_bytes(0x405073, 4)
    bug1_ok = (
        mode0_bytes == bytes.fromhex("4084f6742085ff751c")
        and mode2_bytes == bytes.fromhex("4084f6740583ff017416")
        and vis_call == rva["Cursor::set_visible"]
        and lock_call == rva["Cursor::set_lockState"]
        and replay_flag_bytes == bytes.fromhex("c6422801")
    )
    report["checks"].append(
        {
            "id": "bug1_inverted_cursor_visible",
            "title": "Bug #1: Inverted !visible check in CursorMode.Locked + empty-queue replay (STILL UNFIXED in v1.5.0b)",
            "passed": bug1_ok,
            "evidence": {
                "mode0_check_0x405131": mode0_bytes.hex(),
                "mode2_check_0x4051e7": mode2_bytes.hex(),
                "mode2_set_visible_call_0x4051f5": hex(vis_call) if vis_call else None,
                "mode2_set_lockState_call_0x405201": hex(lock_call) if lock_call else None,
                "empty_queue_set_isReplayed_0x405073": replay_flag_bytes.hex(),
            },
        }
    )

    # --- Bug #2: Gameplay Physics.SyncTransforms + ScreenPointToRay + RaycastNonAlloc ---
    sync_callers = xrefs[rva["Physics::SyncTransforms"]]
    ray_callers = xrefs[rva["Physics::RaycastNonAlloc"]]
    ray_construct_update = pe.resolve_rel32_branch(0x405695, 0xE8)
    proc_ray_hits = pe.scan_calls_in_range(
        0x403470, 0x403D40, {rva["Camera::ScreenPointToRay"]: "Camera::ScreenPointToRay"}
    )
    bug2_ok = (
        sync_callers == [0x405651]
        and ray_callers == [0x405783]
        and ray_construct_update == rva["Camera::ScreenPointToRay"]
        and len(proc_ray_hits) == 4
    )
    report["checks"].append(
        {
            "id": "bug2_per_packet_physics_raycast",
            "title": "Bug #2: Gameplay Physics.SyncTransforms & RaycastNonAlloc (MITIGATED by #4 coalescing, ROOT CAUSE UNFIXED in v1.5.0b)",
            "passed": bug2_ok,
            "evidence": {
                "Physics::SyncTransforms_global_callers": [hex(x) for x in sync_callers],
                "Physics::RaycastNonAlloc_global_callers": [hex(x) for x in ray_callers],
                "Update_ScreenPointToRay_0x405695": hex(ray_construct_update) if ray_construct_update else None,
                "ProcessEventOnInputReceiver_ScreenPointToRay_sites": [hex(x[0]) for x in proc_ray_hits],
            },
        }
    )

    # --- Bug #3: Per-packet Display / Screen / Application.platform queries (+ dead macOS scroll flip) ---
    on_ev_targets = {
        rva["Display::get_systemWidth"]: "Display::get_systemWidth",
        rva["Display::get_systemHeight"]: "Display::get_systemHeight",
        rva["Screen::get_width"]: "Screen::get_width",
        rva["Screen::get_height"]: "Screen::get_height",
        rva["Application::get_platform"]: "Application::get_platform",
    }
    on_ev_hits = pe.scan_calls_in_range(0x402600, 0x40346B, on_ev_targets)
    counts: Dict[str, int] = {}
    for _, name, _ in on_ev_hits:
        counts[name] = counts.get(name, 0) + 1
    osx_ed_check = pe.read_bytes(0x402F25, 4)
    osx_pl_check = pe.read_bytes(0x402F33, 5)
    neg_xmm6_bytes = pe.read_bytes(0x402F38, 10)
    store_xmm7_bytes = pe.read_bytes(0x402F96, 5)
    sign_mask_u32 = struct.unpack("<I", pe.read_bytes(0x22B5460, 4))[0]
    zero_f32 = struct.unpack("<f", pe.read_bytes(0x22B63F0, 4))[0]
    dead_osx_scroll_ok = (
        osx_ed_check == bytes.fromhex("85c0740f")
        and osx_pl_check == bytes.fromhex("83f801750a")
        and neg_xmm6_bytes == bytes.fromhex("0f28f70f57351e25eb01")
        and store_xmm7_bytes == bytes.fromhex("f30f117b1c")
        and sign_mask_u32 == 0x80000000
        and zero_f32 == 0.0
    )
    bug3_ok = (
        counts.get("Display::get_systemWidth", 0) >= 2
        and counts.get("Display::get_systemHeight", 0) >= 2
        and counts.get("Screen::get_width", 0) >= 1
        and counts.get("Screen::get_height", 0) >= 1
        and counts.get("Application::get_platform", 0) >= 2
        and dead_osx_scroll_ok
    )
    report["checks"].append(
        {
            "id": "bug3_on_input_event_metrics_storm",
            "title": "Bug #3: Per-packet Display / Screen / Application.platform queries + dead macOS scroll flip (STILL UNFIXED in v1.5.0b)",
            "passed": bug3_ok,
            "evidence": {
                "call_counts_in_OnInputSystemEvent": counts,
                "dead_osx_scroll_check_0x402f25_osxEditor0": osx_ed_check.hex(),
                "dead_osx_scroll_check_0x402f33_osxPlayer1": osx_pl_check.hex(),
                "dead_osx_scroll_negate_xmm6_0x402f38": neg_xmm6_bytes.hex(),
                "dead_osx_scroll_stores_unnegated_xmm7_0x402f96": store_xmm7_bytes.hex(),
                "rdata_sign_mask_0x22b5460": hex(sign_mask_u32),
            },
        }
    )

    # --- Bug #4: Consecutive MousePosition coalescing (FIXED BY OFFICIAL v1.5.0 / v1.5.0b!) ---
    rb_cap_bytes = pe.read_bytes(0x405D7A, 5)
    coalesce_cmp = pe.read_bytes(0x405345, 9)
    coalesce_addss = pe.read_bytes(0x40541B, 14)
    bug4_fixed = (
        rb_cap_bytes == bytes.fromhex("ba00020000")
        and coalesce_cmp == bytes.fromhex("83fe060f8512010000")
        and coalesce_addss == bytes.fromhex("f3450f5844ce20f3410f587cce24")
    )
    report["checks"].append(
        {
            "id": "bug4_ringbuffer_layout",
            "title": "Bug #4: Consecutive MousePosition coalescing in InputManager.Update (FIXED BY OFFICIAL v1.5.0+; also mitigates #2/#5 burst)",
            "passed": bug4_fixed,
            "evidence": {
                "ctor_capacity_0x405d7a": rb_cap_bytes.hex(),
                "coalesce_cmp_type6_0x405345": coalesce_cmp.hex(),
                "coalesce_delta_addss_0x40541b": coalesce_addss.hex(),
            },
        }
    )

    # --- Bug #5: Gameplay cursor Transform & Material writes ---
    ghost_hits = pe.scan_calls_in_range(
        0x598BC0,
        0x598D80,
        {
            rva["Transform::set_localPosition"]: "Transform::set_localPosition",
            rva["Transform::get_position"]: "Transform::get_position",
        },
    )
    sky_hits = pe.scan_calls_in_range(
        0x595B10,
        0x596940,
        {
            rva["Material::SetTextureOffset(int,Vec2)"]: "Material::SetTextureOffset(int,Vec2)",
            rva["Material::SetFloat(int,float)"]: "Material::SetFloat(int,float)",
            rva["Material::set_color"]: "Material::set_color",
        },
    )
    sky_counts: Dict[str, int] = {}
    for _, n, _ in sky_hits:
        sky_counts[n] = sky_counts.get(n, 0) + 1
    bug5_ok = (
        [r for r, _, _ in ghost_hits] == [0x598C91, 0x598CB1, 0x598CE6]
        and sky_counts.get("Material::SetTextureOffset(int,Vec2)", 0) == 4
        and sky_counts.get("Material::SetFloat(int,float)", 0) == 4
        and sky_counts.get("Material::set_color", 0) == 2
    )
    report["checks"].append(
        {
            "id": "bug5_gameplay_cursor_visual_storm",
            "title": "Bug #5: Gameplay Transform (write->read->write) & Material writes (MITIGATED by #4 coalescing, ROOT CAUSE UNFIXED in v1.5.0b)",
            "passed": bug5_ok,
            "evidence": {
                "SetGhostCursorPos_calls": [{hex(r): n} for r, n, _ in ghost_hits],
                "UpdateSkyCursorMat_counts": sky_counts,
            },
        }
    )

    # --- Bug #6: GameScene::OnDestroy() leaks 1000 Hz AudioClockTracker thread ---
    ondestroy_blob = pe.read_bytes(0x67B780, 0x67BA38 - 0x67B780)
    disposed_offsets: List[int] = []
    pos = 0
    while True:
        idx = ondestroy_blob.find(b"\x48\x8b\x8b", pos)
        if idx == -1 or idx + 7 > len(ondestroy_blob):
            break
        disp = struct.unpack_from("<I", ondestroy_blob, idx + 3)[0]
        disposed_offsets.append(disp)
        pos = idx + 3

    stop_callers = xrefs[rva["AudioClockTracker::StopAndDispose"]]
    ctor_callers = xrefs[rva["AudioClockTracker::.ctor"]]
    stop_clear_running = pe.read_bytes(0x369D39, 4)
    stop_mre_set = pe.resolve_rel32_branch(0x369D4D, 0xE8)
    stop_thread_join = pe.resolve_rel32_branch(0x369D5D, 0xE8)
    ctor_set_running = pe.read_bytes(0x36A1C7, 4)
    wait_ms_const = struct.unpack_from("<d", pe.read_bytes(0x22B6100, 8), 0)[0]
    worker_from_ms = pe.resolve_rel32_branch(0x36A96B, 0xE8)
    worker_mre_wait = pe.resolve_rel32_branch(0x36A97E, 0xE8)
    worker_mre_reset = pe.resolve_rel32_branch(0x36A98E, 0xE8)
    worker_loop_cmp = pe.read_bytes(0x36A993, 5)
    bug6_ok = (
        disposed_offsets == [0x170, 0x180, 0x178, 0x1A0, 0x190, 0x1B0, 0x1C0]
        and 0x1E8 not in disposed_offsets
        and stop_callers == [0x67DB6F]
        and ctor_callers == [0x67DB8C, 0x680579]
        and stop_clear_running == bytes.fromhex("c6412800")
        and stop_mre_set == rva["ManualResetEventSlim::Set"]
        and stop_thread_join == rva["Thread::Join()"]
        and ctor_set_running == bytes.fromhex("c6472801")
        and wait_ms_const == 1.0
        and worker_from_ms == rva["TimeSpan::FromMilliseconds"]
        and worker_mre_wait == rva["ManualResetEventSlim::Wait(TimeSpan)"]
        and worker_mre_reset == rva["ManualResetEventSlim::Reset"]
        and worker_loop_cmp == bytes.fromhex("41807d2800")
    )
    report["checks"].append(
        {
            "id": "bug6_audio_clock_thread_leak",
            "title": "Bug #6: GameScene::OnDestroy() omits AudioClockTracker (+0x1e8) 1000 Hz thread stop (STILL UNFIXED in v1.5.0b)",
            "passed": bug6_ok,
            "evidence": {
                "OnDestroy_disposed_field_offsets": [hex(x) for x in disposed_offsets],
                "OnDestroy_touches_0x1e8": 0x1E8 in disposed_offsets,
                "StopAndDispose_0x369d30_global_callers": [hex(x) for x in stop_callers],
                "AudioClockTracker_ctor_global_callers": [hex(x) for x in ctor_callers],
                "WorkerLoop_wait_interval_ms": wait_ms_const,
            },
        }
    )

    # --- Bug #7: Legacy VideoPlayer & JudgementLine RenderTexture::Release() without Object::Destroy() ---
    c2d_rt_release = pe.resolve_rel32_branch(0x5B4A90, 0xE8)
    mesh_rt_release = pe.resolve_rel32_branch(0x5B5CD1, 0xE8)
    jl_rt_releases = [
        pe.resolve_rel32_branch(0x39AAC2, 0xE8),
        pe.resolve_rel32_branch(0x39AAF7, 0xE8),
        pe.resolve_rel32_branch(0x39AB2F, 0xE8),
    ]
    c2d_destroy_hits = pe.scan_calls_in_range(0x5B4A50, 0x5B4AA0, {rva["Object::Destroy(obj)"]: "Object::Destroy"})
    mesh_destroy_hits = pe.scan_calls_in_range(0x5B5C90, 0x5B5CE0, {rva["Object::Destroy(obj)"]: "Object::Destroy"})
    jl_destroy_hits = pe.scan_calls_in_range(0x39AAA0, 0x39AB40, {rva["Object::Destroy(obj)"]: "Object::Destroy"})
    bug7_ok = (
        c2d_rt_release == rva["RenderTexture::Release"]
        and mesh_rt_release == rva["RenderTexture::Release"]
        and all(x == rva["RenderTexture::Release"] for x in jl_rt_releases)
        and len(c2d_destroy_hits) == 0
        and len(mesh_destroy_hits) == 0
        and len(jl_destroy_hits) == 0
    )
    report["checks"].append(
        {
            "id": "bug7_rendertexture_native_leak",
            "title": "Bug #7: Legacy C2DVideoPlayer / GenericMeshVideoPlayer / JudgementLineMeshEffect Release() RTs without Object.Destroy() (STILL UNFIXED in v1.5.0b)",
            "passed": bug7_ok,
            "evidence": {
                "C2DVideoPlayer_OnDestroy_Release_0x5b4a90": hex(c2d_rt_release) if c2d_rt_release else None,
                "GenericMeshVideoPlayer_OnDestroy_Release_0x5b5cd1": hex(mesh_rt_release) if mesh_rt_release else None,
                "JudgementLineMeshEffect_OnDisable_3x_Release": [hex(x) if x else None for x in jl_rt_releases],
                "Object_Destroy_calls_in_RT_teardown_blocks": len(c2d_destroy_hits) + len(mesh_destroy_hits) + len(jl_destroy_hits),
            },
        }
    )

    # --- Bug #8: Uncapped VideoPlayer RT (0 skipOnDrop callers) & FMOD default 256x3 DSP buffer ---
    skip_drop_callers = xrefs[rva["VideoPlayer::set_skipOnDrop"]]
    c2d_rt_ctor = pe.resolve_rel32_branch(0x5B5815, 0xE8)
    c2d_set_target = pe.resolve_rel32_branch(0x5B5842, 0xE8)
    fmod_buf_len_bytes = pe.read_bytes(0x36E9CB, 11)
    fmod_num_buf_bytes = pe.read_bytes(0x36E9D6, 11)
    fmod_set_dsp_call = pe.resolve_rel32_branch(0x36EAB0, 0xE8)
    bug8_ok = (
        len(skip_drop_callers) == 0
        and c2d_rt_ctor == rva["RenderTexture::.ctor(desc)"]
        and c2d_set_target == rva["VideoPlayer::set_targetTexture"]
        and fmod_buf_len_bytes == bytes.fromhex("c784248000000000010000")
        and fmod_num_buf_bytes == bytes.fromhex("c784248400000003000000")
        and fmod_set_dsp_call == rva["FMOD.System::setDSPBufferSize"]
    )
    report["checks"].append(
        {
            "id": "bug8_video_rt_and_fmod_dsp",
            "title": "Bug #8: Uncapped VideoPlayer RT (0 skipOnDrop callers) & FMOD default 256x3 DSP buffer (STILL UNFIXED in v1.5.0b)",
            "passed": bug8_ok,
            "evidence": {
                "VideoPlayer_set_skipOnDrop_global_callers": len(skip_drop_callers),
                "C2DVideoPlayer_rt_ctor_0x5b5815": hex(c2d_rt_ctor) if c2d_rt_ctor else None,
                "C2DVideoPlayer_set_targetTexture_0x5b5842": hex(c2d_set_target) if c2d_set_target else None,
                "FMOD_setDSPBufferSize_call_0x36eab0": hex(fmod_set_dsp_call) if fmod_set_dsp_call else None,
            },
        }
    )

    # --- Bug #9: All 12 Boss SpecialScene_*.Update() thrash Material.DisableKeyword -> EnableKeyword ---
    dis_kw_callers = xrefs[rva["Material::DisableKeyword(LocalKeyword)"]]
    en_kw_callers = xrefs[rva["Material::EnableKeyword(LocalKeyword)"]]
    bug9_ok = len(dis_kw_callers) == 79 and len(en_kw_callers) == 78
    report["checks"].append(
        {
            "id": "bug9_boss_specialscene_keyword_thrash",
            "title": "Bug #9: All 12 Boss SpecialScene_*.Update() thrash Material.DisableKeyword -> EnableKeyword every frame (STILL UNFIXED in v1.5.0b)",
            "passed": bug9_ok,
            "evidence": {
                "Material_DisableLocalKeyword_global_callers": len(dis_kw_callers),
                "Material_EnableLocalKeyword_global_callers": len(en_kw_callers),
            },
        }
    )

    # --- Bug #10: Zero Shader warmup callers + 15 Hub::AddRenderGraph & 30 Game/Rendering CreateRenderGraphTexture sites ---
    warmup_all_callers = xrefs[rva["Shader::WarmupAllShaders"]]
    svc_warmup_callers = xrefs[rva["ShaderVariantCollection::WarmUp"]]
    add_rg_callers = xrefs[rva["Hub::AddRenderGraph"]]
    create_rg_game_callers = [
        x for x in xrefs[rva["UniversalRenderer::CreateRenderGraphTexture(desc)"]] if 0x380000 <= x < 0x700000
    ]
    bug10_ok = (
        len(warmup_all_callers) == 0
        and len(svc_warmup_callers) == 0
        and len(add_rg_callers) == 15
        and len(create_rg_game_callers) == 30
    )
    report["checks"].append(
        {
            "id": "bug10_zero_shader_warmup_and_boss_rendergraph",
            "title": "Bug #10: Zero Shader warmup callers + 15 custom RenderGraph passes / 30 Game/Rendering RG textures (STILL UNFIXED in v1.5.0b)",
            "passed": bug10_ok,
            "evidence": {
                "Shader_WarmupAllShaders_callers": len(warmup_all_callers),
                "ShaderVariantCollection_WarmUp_callers": len(svc_warmup_callers),
                "Hub_AddRenderGraph_callers": len(add_rg_callers),
                "CreateRenderGraphTexture_game_and_rendering_callers": len(create_rg_game_callers),
            },
        }
    )

    # --- Bug #11: FMOD.System.getDriverInfo sample rate passed unclamped (>192 kHz) ---
    fmod_driver_info_callers = xrefs[rva["FMOD.System::getDriverInfo"]]
    fmod_sw_fmt_callers = xrefs[rva["FMOD.System::setSoftwareFormat"]]
    fmod_init_get_driver = pe.resolve_rel32_branch(0x36E6A2, 0xE8)
    fmod_init_set_sw_fmt = pe.resolve_rel32_branch(0x36E740, 0xE8)
    fmod_clock_load_bytes = pe.read_bytes(0x36E6BE, 8)
    fmod_sw_load_bytes = pe.read_bytes(0x36E73A, 6)
    fmod_init_slice = pe.read_bytes(0x36E6A2, 0x36E745 - 0x36E6A2)
    has_192k_clamp_const = struct.pack("<I", 192000) in fmod_init_slice
    bug11_ok = (
        fmod_init_get_driver == rva["FMOD.System::getDriverInfo"]
        and fmod_init_set_sw_fmt == rva["FMOD.System::setSoftwareFormat"]
        and fmod_sw_fmt_callers == [0x36E740]
        and fmod_clock_load_bytes == bytes.fromhex("660f6eb1c8000000")
        and fmod_sw_load_bytes == bytes.fromhex("8b92c8000000")
        and not has_192k_clamp_const
    )
    report["checks"].append(
        {
            "id": "bug11_fmod_unclamped_high_sample_rate",
            "title": "Bug #11: FMOD.System.getDriverInfo rate passed unclamped (>192 kHz) to audio clock & setSoftwareFormat (STILL UNFIXED in v1.5.0b)",
            "passed": bug11_ok,
            "evidence": {
                "FMOD_getDriverInfo_callers": [hex(x) for x in fmod_driver_info_callers],
                "FMOD_setSoftwareFormat_callers": [hex(x) for x in fmod_sw_fmt_callers],
                "has_192000_clamp_constant_between_calls": has_192k_clamp_const,
            },
        }
    )

    # --- Bug #12: FMOD device events swallowed + single setDriver caller + BOTH Settings UIs short-circuit ---
    fmod_set_driver_callers = xrefs[rva["FMOD.System::setDriver"]]
    fmod_set_cb_callers = xrefs[rva["FMOD.System::setCallbackRaw"]]
    cb_mask_bytes = pe.read_bytes(0x36EECE, 6)
    cb_reg_target = pe.resolve_rel32_branch(0x36EED7, 0xE8)
    dta_test_kind1 = pe.read_bytes(0x36BD88, 5)
    dta_set_dirty = pe.read_bytes(0x36BE7A, 4)
    old_ui_get_str = pe.resolve_rel32_branch(0x5C9774, 0xE8)
    old_ui_str_neq = pe.resolve_rel32_branch(0x5C9782, 0xE8)
    old_ui_skip = pe.read_bytes(0x5C9787, 4)
    new_ui_get_str = pe.resolve_rel32_branch(0x5F2FD8, 0xE8)
    new_ui_str_neq = pe.resolve_rel32_branch(0x5F2FE6, 0xE8)
    new_ui_skip = pe.read_bytes(0x5F2FEB, 4)
    bug12_ok = (
        fmod_set_driver_callers == [0x36E633]
        and cb_mask_bytes == bytes.fromhex("41b863200000")
        and cb_reg_target == rva["FMOD.System::setCallbackRaw"]
        and 0x36EED7 in fmod_set_cb_callers
        and dta_test_kind1 == bytes.fromhex("41f604ce01")
        and dta_set_dirty == bytes.fromhex("c6414001")
        and old_ui_get_str == rva["PlayerPrefs::GetString"]
        and old_ui_str_neq == rva["String::op_Inequality"]
        and old_ui_skip == bytes.fromhex("84c0745f")
        and new_ui_get_str == rva["PlayerPrefs::GetString"]
        and new_ui_str_neq == rva["String::op_Inequality"]
        and new_ui_skip == bytes.fromhex("84c07449")
    )
    report["checks"].append(
        {
            "id": "bug12_fmod_device_events_swallowed_and_ui_desync",
            "title": "Bug #12: FMOD device events (0x2003) swallowed in _DtA, single setDriver caller, BOTH Settings UIs short-circuit on PlayerPrefs (STILL UNFIXED in v1.5.0b)",
            "passed": bug12_ok,
            "evidence": {
                "FMOD_setDriver_callers": [hex(x) for x in fmod_set_driver_callers],
                "legacy_ui_short_circuit_0x5c9787": old_ui_skip.hex(),
                "new_LayerCanvas_ui_short_circuit_0x5f2feb": new_ui_skip.hex(),
            },
        }
    )

    # --- Bug #13: BackgroundDiamond & JudgementLineMeshEffect 16-pass blur chain + 8 transient RTs ---
    diamond_blur_calls = [x for x in xrefs[rva["BackgroundDiamond::_M"]] if 0x396830 <= x < 0x397270]
    jline_blur_calls = [x for x in xrefs[rva["JudgementLineMeshEffect::_V"]] if 0x39CE60 <= x < 0x39D860]
    diamond_rt_calls = [x for x in create_rg_game_callers if 0x396830 <= x < 0x397270]
    jline_rt_calls = [x for x in create_rg_game_callers if 0x39CE60 <= x < 0x39D860]
    bug13_ok = (
        len(diamond_blur_calls) == 7
        and len(jline_blur_calls) == 7
        and len(diamond_rt_calls) == 4
        and len(jline_rt_calls) == 4
    )
    report["checks"].append(
        {
            "id": "bug13_gameplay_vfx_16pass_blur_chain",
            "title": "Bug #13: BackgroundDiamond (1+7) & JudgementLineMeshEffect (1+7) run 16 RenderGraph passes + 8 transient RTs every frame (UNFIXED in v1.5.0b)",
            "passed": bug13_ok,
            "evidence": {
                "BackgroundDiamond_blur_step_calls": len(diamond_blur_calls),
                "BackgroundDiamond_transient_RTs": len(diamond_rt_calls),
                "JudgementLine_blur_step_calls": len(jline_blur_calls),
                "JudgementLine_transient_RTs": len(jline_rt_calls),
            },
        }
    )

    # --- Bug #14: FMOD-UpdateThread (_dtA) 120 Hz busy-spin loop with zero Thread.Sleep ---
    fmod_update_callers = xrefs[rva["FMOD.System::update"]]
    spin_interval_sec = struct.unpack_from("<d", pe.read_bytes(0x22B60D8, 8), 0)[0]
    sleep_calls_in_dta = pe.scan_calls_in_range(
        0x36F4D0,
        0x36FDBB,
        {
            rva["Thread::Sleep(int)"]: "Thread::Sleep(int)",
            rva["Thread::Sleep(TimeSpan)"]: "Thread::Sleep(TimeSpan)",
        },
    )
    bug14_ok = (
        fmod_update_callers == [0x36F746]
        and abs(spin_interval_sec - (1.0 / 120.0)) < 1e-9
        and len(sleep_calls_in_dta) == 0
    )
    report["checks"].append(
        {
            "id": "bug14_fmod_update_thread_120hz_busy_spin",
            "title": "Bug #14: FMOD-UpdateThread (_dtA) busy-spins at 120 Hz (1/120 s) with zero Thread.Sleep, pinning 1 CPU core at 100% (UNFIXED in v1.5.0b)",
            "passed": bug14_ok,
            "evidence": {
                "FMOD_System_update_sole_caller": [hex(x) for x in fmod_update_callers],
                "poll_interval_sec_0x22b60d8": round(spin_interval_sec, 9),
                "Thread_Sleep_calls_in_dtA": len(sleep_calls_in_dta),
            },
        }
    )

    report["all_passed"] = all(c["passed"] for c in report["checks"])
    return report


def verify_all(pe: PE64Image, profile: str = "auto") -> Dict:
    if profile == "v1.0.7b":
        return verify_v107b(pe)
    if profile == "v1.5.0":
        return verify_v150(pe)
    if profile == "v1.5.0b":
        return verify_v150b(pe)
    if pe.sha256 == EXPECTED_SHA256_V150B:
        return verify_v150b(pe)
    if pe.sha256 == EXPECTED_SHA256_V150:
        return verify_v150(pe)
    if pe.sha256 == EXPECTED_SHA256_V107B:
        return verify_v107b(pe)
    # Default to latest profile when SHA-256 is unknown
    return verify_v150b(pe)


def print_human(report: Dict) -> None:
    print("=" * 72)
    print(f"In Falsus ({report['profile']}) — Read-Only Static Disassembly Bug Verification")
    print("=" * 72)
    print(f"File size : {report['file_size']:,} bytes")
    print(f"SHA-256   : {report['sha256']}")
    print(f"Match     : {'YES (' + report['build_label'] + ')' if report['sha256_match'] else 'NO (different build!)'}")
    print(f"ImageBase : {report['image_base']}")
    if "warning" in report:
        print(f"[WARNING] {report['warning']}")
    print("-" * 72)

    passed_count = 0
    for c in report["checks"]:
        status = "PASS" if c["passed"] else "FAIL"
        if c["passed"]:
            passed_count += 1
        print(f"[{status}] {c['title']}")
        for k, v in c["evidence"].items():
            print(f"       {k}: {v}")
    print("-" * 72)
    print(f"Summary: {passed_count}/{len(report['checks'])} checks verified against binary.")
    print("=" * 72)


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Read-only static verifier for the 14 documented bugs in In Falsus (GameAssembly.dll)."
    )
    parser.add_argument("game_assembly_dll", help="Path to GameAssembly.dll")
    parser.add_argument("--json", action="store_true", help="Output machine-readable JSON")
    parser.add_argument(
        "--profile",
        choices=["auto", "v1.0.7b", "v1.5.0", "v1.5.0b"],
        default="auto",
        help="Target official build profile (default: auto-detect by SHA-256)",
    )
    args = parser.parse_args()

    if not os.path.isfile(args.game_assembly_dll):
        print(f"Error: file not found: {args.game_assembly_dll}", file=sys.stderr)
        return 2

    try:
        pe = PE64Image(args.game_assembly_dll)
        report = verify_all(pe, profile=args.profile)
    except Exception as exc:
        print(f"Error parsing PE binary: {exc}", file=sys.stderr)
        return 2

    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print_human(report)

    return 0 if report["all_passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
