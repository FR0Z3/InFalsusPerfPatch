#!/usr/bin/env python3
"""
In Falsus (v1.0.7b / Steam BuildID 26151514) Read-Only Static Bug Verifier
=========================================================================

Independently verifies all 12 performance & stability defects directly against a local copy
of `GameAssembly.dll` using only Python 3's standard library.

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

EXPECTED_SHA256 = "0314adaedf482bb9c3d8d300b69e1fa47235aaf618033c03bd631ade567ab98f"
EXPECTED_IMAGE_BASE = 0x180000000

# Verified v1.0.7b (Unity 6000.3.9f1 / IL2CPP) method RVAs
RVA = {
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


def verify_all(pe: PE64Image) -> Dict:
    sha_match = pe.sha256 == EXPECTED_SHA256
    report = {
        "file_size": pe.size,
        "sha256": pe.sha256,
        "expected_sha256": EXPECTED_SHA256,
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
            "SHA-256 differs from verified v1.0.7b (BuildID 26151514). "
            "Fixed-RVA checks below may fail if the game was updated."
        )

    # Single whole-binary E8 xref pass for all targets of interest
    xrefs = pe.scan_e8_callers(
        [
            RVA["Physics::SyncTransforms"],
            RVA["Physics::RaycastNonAlloc"],
            RVA["AudioClockTracker::StopAndDispose"],
            RVA["AudioClockTracker::.ctor"],
            RVA["Material::SetTextureOffset(int,Vec2)"],
            RVA["Material::SetTextureOffsetImpl"],
            RVA["Material::set_color"],
            RVA["VideoPlayer::set_skipOnDrop"],
            RVA["RenderTexture::Release"],
            RVA["Material::DisableKeyword(LocalKeyword)"],
            RVA["Material::EnableKeyword(LocalKeyword)"],
            RVA["Shader::WarmupAllShaders"],
            RVA["ShaderVariantCollection::WarmUp"],
            RVA["ShaderVariantCollection::WarmUp_Injected"],
            RVA["Hub::AddRenderGraph"],
            RVA["UniversalRenderer::CreateRenderGraphTexture(desc)"],
            RVA["FMOD.System::getDriverInfo"],
            RVA["FMOD.System::setSoftwareFormat"],
            RVA["FMOD.System::setDriver"],
            RVA["FMOD.System::setCallbackRaw"],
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
        and vis_call == RVA["Cursor::set_visible"]
        and lock_call == RVA["Cursor::set_lockState"]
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
    sync_callers = xrefs[RVA["Physics::SyncTransforms"]]
    ray_callers = xrefs[RVA["Physics::RaycastNonAlloc"]]
    ray_construct_update = pe.resolve_rel32_branch(0x4D8CDF, 0xE8)
    proc_ray_hits = pe.scan_calls_in_range(
        0x4D72E0, 0x4D7980, {RVA["Camera::ScreenPointToRay"]: "Camera::ScreenPointToRay"}
    )
    bug2_ok = (
        sync_callers == [0x4D8CAB]
        and ray_callers == [0x4D8D9D]
        and ray_construct_update == RVA["Camera::ScreenPointToRay"]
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
        RVA["Display::get_main"]: "Display::get_main",
        RVA["Display::get_systemWidth"]: "Display::get_systemWidth",
        RVA["Display::get_systemHeight"]: "Display::get_systemHeight",
        RVA["Screen::get_width"]: "Screen::get_width",
        RVA["Screen::get_height"]: "Screen::get_height",
        RVA["Application::get_platform"]: "Application::get_platform",
    }
    on_ev_hits = pe.scan_calls_in_range(0x4D65C0, 0x4D72D5, on_ev_targets)
    counts: Dict[str, int] = {}
    for _, name, _ in on_ev_hits:
        counts[name] = counts.get(name, 0) + 1
    # Also verify the dead macOS scroll-inversion block at 0x4d6e4e..0x4d6ecc:
    # checks OSXEditor (0) & OSXPlayer (1), negates scroll.y into xmm9, compares xmm9 != 0,
    # then enqueues ORIGINAL un-negated xmm6 (scroll.y) at 0x4d6ecc!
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
            RVA["Transform::set_localPosition"]: "Transform::set_localPosition",
            RVA["Transform::get_position"]: "Transform::get_position",
        },
    )
    sky_hits = pe.scan_calls_in_range(
        0x6740D0,
        0x674EE0,
        {
            RVA["Material::SetTextureOffset(int,Vec2)"]: "Material::SetTextureOffset(int,Vec2)",
            RVA["Material::SetFloat(int,float)"]: "Material::SetFloat(int,float)",
            RVA["Material::set_color"]: "Material::set_color",
        },
    )
    tex_impl_callers = xrefs[RVA["Material::SetTextureOffsetImpl"]]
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
    # Scan mov rcx, QWORD PTR [rbx + disp32] (48 8b 8b <disp32>) inside GameScene::OnDestroy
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

    stop_callers = xrefs[RVA["AudioClockTracker::StopAndDispose"]]
    ctor_callers = xrefs[RVA["AudioClockTracker::.ctor"]]
    stop_clear_running = pe.read_bytes(0x43D599, 4)  # mov BYTE PTR [rcx+0x28], 0 (c6 41 28 00)
    stop_mre_set = pe.resolve_rel32_branch(0x43D5AD, 0xE8)
    stop_thread_join = pe.resolve_rel32_branch(0x43D5BD, 0xE8)
    ctor_set_running = pe.read_bytes(0x43D693, 4)  # mov BYTE PTR [rdi+0x28], 1 (c6 47 28 01)
    wait_ms_const = struct.unpack_from("<d", pe.read_bytes(0x2609110, 8), 0)[0]
    worker_from_ms = pe.resolve_rel32_branch(0x43E003, 0xE8)
    worker_mre_wait = pe.resolve_rel32_branch(0x43E01A, 0xE8)
    worker_mre_reset = pe.resolve_rel32_branch(0x43E02A, 0xE8)
    worker_loop_cmp = pe.read_bytes(0x43E02F, 4)  # cmp BYTE PTR [rbp+0x28], 0 (80 7d 28 00)

    bug6_ok = (
        disposed_offsets == [0x170, 0x180, 0x178, 0x1A0, 0x190, 0x1B0, 0x1C0]
        and 0x1E8 not in disposed_offsets
        and stop_callers == [0x70960F]
        and ctor_callers == [0x70962C, 0x709949]
        and stop_clear_running == bytes.fromhex("c6412800")
        and stop_mre_set == RVA["ManualResetEventSlim::Set"]
        and stop_thread_join == RVA["Thread::Join()"]
        and ctor_set_running == bytes.fromhex("c6472801")
        and wait_ms_const == 1.0
        and worker_from_ms == RVA["TimeSpan::FromMilliseconds"]
        and worker_mre_wait == RVA["ManualResetEventSlim::Wait(TimeSpan)"]
        and worker_mre_reset == RVA["ManualResetEventSlim::Reset"]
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
        0x6AC3D2, 0x6AC414, {RVA["Object::Destroy(obj)"]: "Object::Destroy"}
    )
    mesh_destroy_hits = pe.scan_calls_in_range(
        0x6AD6F2, 0x6AD739, {RVA["Object::Destroy(obj)"]: "Object::Destroy"}
    )
    jl_destroy_hits = pe.scan_calls_in_range(
        0x4758E0, 0x475980, {RVA["Object::Destroy(obj)"]: "Object::Destroy"}
    )
    bug7_ok = (
        c2d_rt_release == RVA["RenderTexture::Release"]
        and mesh_rt_release == RVA["RenderTexture::Release"]
        and all(x == RVA["RenderTexture::Release"] for x in jl_rt_releases)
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
    skip_drop_callers = xrefs[RVA["VideoPlayer::set_skipOnDrop"]]
    c2d_rt_ctor = pe.resolve_rel32_branch(0x6AD22A, 0xE8)
    c2d_set_target = pe.resolve_rel32_branch(0x6AD25F, 0xE8)
    fmod_buf_len_bytes = pe.read_bytes(0x443236, 8)  # mov DWORD PTR [rsp+0x50], 0x100 (c7 44 24 50 00 01 00 00)
    fmod_num_buf_bytes = pe.read_bytes(0x44323E, 11)  # mov DWORD PTR [rsp+0x88], 0x3  (c7 84 24 88 00 00 00 03 00 00 00)
    fmod_set_dsp_call = pe.resolve_rel32_branch(0x443398, 0xE8)
    bug8_ok = (
        len(skip_drop_callers) == 0
        and c2d_rt_ctor == RVA["RenderTexture::.ctor(desc)"]
        and c2d_set_target == RVA["VideoPlayer::set_targetTexture"]
        and fmod_buf_len_bytes == bytes.fromhex("c744245000010000")
        and fmod_num_buf_bytes == bytes.fromhex("c784248800000003000000")
        and fmod_set_dsp_call == RVA["FMOD.System::setDSPBufferSize"]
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
    dis_kw_callers = xrefs[RVA["Material::DisableKeyword(LocalKeyword)"]]
    en_kw_callers = xrefs[RVA["Material::EnableKeyword(LocalKeyword)"]]
    ss_dis_counts = []
    ss_en_counts = []
    for lo, hi in special_scene_updates:
        ss_dis_counts.append(sum(1 for x in dis_kw_callers if lo <= x < hi))
        ss_en_counts.append(sum(1 for x in en_kw_callers if lo <= x < hi))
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
    warmup_all_callers = xrefs[RVA["Shader::WarmupAllShaders"]]
    svc_warmup_callers = (
        xrefs[RVA["ShaderVariantCollection::WarmUp"]]
        + xrefs[RVA["ShaderVariantCollection::WarmUp_Injected"]]
    )
    add_rg_callers = xrefs[RVA["Hub::AddRenderGraph"]]
    create_rg_game_callers = [
        x for x in xrefs[RVA["UniversalRenderer::CreateRenderGraphTexture(desc)"]] if 0x460000 <= x < 0x750000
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

    # --- Bug #11 (v1.4.2): FMOD.System.getDriverInfo sample rate passed unclamped to audio clock & setSoftwareFormat (>192 kHz fails with ERR_INVALID_PARAM) ---
    fmod_driver_info_callers = xrefs[RVA["FMOD.System::getDriverInfo"]]
    fmod_sw_fmt_callers = xrefs[RVA["FMOD.System::setSoftwareFormat"]]
    fmod_init_get_driver = pe.resolve_rel32_branch(0x442EEC, 0xE8)
    fmod_init_set_sw_fmt = pe.resolve_rel32_branch(0x442F8B, 0xE8)
    # 0x442F08: mov ebx, DWORD PTR [rcx+0xc8] (8b 99 c8 00 00 00) -> feeds audio clock ratios (+0xD0 / +0xD8)
    # 0x442F85: mov edx, DWORD PTR [rdx+0xc8] (8b 92 c8 00 00 00) -> feeds setSoftwareFormat(sampleRate, 0, 2)
    fmod_clock_load_bytes = pe.read_bytes(0x442F08, 6)
    fmod_sw_load_bytes = pe.read_bytes(0x442F85, 6)
    fmod_init_slice = pe.read_bytes(0x442EEC, 0x442F90 - 0x442EEC)
    has_192k_clamp_const = struct.pack("<I", 192000) in fmod_init_slice
    bug11_ok = (
        fmod_init_get_driver == RVA["FMOD.System::getDriverInfo"]
        and fmod_init_set_sw_fmt == RVA["FMOD.System::setSoftwareFormat"]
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

    # --- Bug #12 (v1.5.0): FMOD device change events (0x2003) swallowed in _MGA + single setDriver caller + Settings UI PlayerPrefs desync ---
    fmod_set_driver_callers = xrefs[RVA["FMOD.System::setDriver"]]
    fmod_set_cb_callers = xrefs[RVA["FMOD.System::setCallbackRaw"]]
    # _J._IF::_lGA @ 0x443848: mov r8d, 0x2063 (41 b8 63 20 00 00) followed by call setCallbackRaw @ 0x443851
    cb_mask_bytes = pe.read_bytes(0x443848, 6)
    cb_reg_target = pe.resolve_rel32_branch(0x443851, 0xE8)
    # _J._IF::_MGA @ 0x43FD97: test byte ptr [rdi + 8*rcx], 1 (f6 04 cf 01); @ 0x43FE75: mov byte ptr [rcx + 0x40], 1 (c6 41 40 01)
    mga_test_kind1 = pe.read_bytes(0x43FD97, 4)
    mga_set_dirty = pe.read_bytes(0x43FE75, 4)
    # _yA::_iK (audio device dropdown click handler): compares picked GUID vs PlayerPrefs.GetString instead of actual FMOD driver
    ik_get_string = pe.resolve_rel32_branch(0x6C3DA0, 0xE8)
    ik_str_neq = pe.resolve_rel32_branch(0x6C3DAE, 0xE8)
    ik_skip_branch = pe.read_bytes(0x6C3DB3, 4)  # test al, al; je +0x74 (84 c0 74 74) -> skips _FK()
    bug12_ok = (
        fmod_set_driver_callers == [0x442E6A]
        and cb_mask_bytes == bytes.fromhex("41b863200000")
        and cb_reg_target == RVA["FMOD.System::setCallbackRaw"]
        and 0x443851 in fmod_set_cb_callers
        and mga_test_kind1 == bytes.fromhex("f604cf01")
        and mga_set_dirty == bytes.fromhex("c6414001")
        and ik_get_string == RVA["PlayerPrefs::GetString"]
        and ik_str_neq == RVA["String::op_Inequality"]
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


def print_human(report: Dict) -> None:
    print("=" * 72)
    print("In Falsus (v1.0.7b) — Read-Only Static Disassembly Bug Verification")
    print("=" * 72)
    print(f"File size : {report['file_size']:,} bytes")
    print(f"SHA-256   : {report['sha256']}")
    print(f"Match     : {'YES (v1.0.7b / BuildID 26151514)' if report['sha256_match'] else 'NO (different build!)'}")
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
        description="Read-only static verifier for the 12 documented bugs in In Falsus (GameAssembly.dll)."
    )
    parser.add_argument("game_assembly_dll", help="Path to GameAssembly.dll")
    parser.add_argument("--json", action="store_true", help="Output machine-readable JSON")
    args = parser.parse_args()

    if not os.path.isfile(args.game_assembly_dll):
        print(f"Error: file not found: {args.game_assembly_dll}", file=sys.stderr)
        return 2

    try:
        pe = PE64Image(args.game_assembly_dll)
        report = verify_all(pe)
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
