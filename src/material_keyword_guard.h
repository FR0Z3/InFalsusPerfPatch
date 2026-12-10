#pragma once

#include <cstddef>
#include <cstdint>

namespace mousefix {

// Exact Unity 6000.3 (IL2CPP x64) layout of UnityEngine.Rendering.LocalKeyword.
// Verified in GameAssembly.dll (0x21a7930 / 0x21a7d00):
//   +0x00 m_SpaceInfo (LocalKeywordSpace / IntPtr, 8 bytes)
//   +0x08 m_Name      (Il2CppString*, 8 bytes)
//   +0x10 m_Index     (uint32_t, 4 bytes) + 4 bytes tail padding
struct LocalKeywordABI {
    uint64_t space_info;
    void* name;
    uint32_t index;
    uint32_t pad;
};

static_assert(sizeof(LocalKeywordABI) == 24,
              "LocalKeywordABI must match UnityEngine.Rendering.LocalKeyword (24 bytes)");

enum class KeywordAction : uint8_t {
    Executed = 0,          // Native call was executed
    Deferred = 1,          // DisableKeyword deferred until scope exit or EnableKeyword
    SkippedRedundant = 2,  // Keyword was already in target committed state
    SkippedCancelled = 3,  // Deferred Disable + matching Enable cancelled out (0 native calls)
    ExecutedCancelledPending = 4, // Deferred Disable cancelled while Unknown -> Enable executed once
};

// Pure-logic, zero-heap transaction guard for Layer 10:
// Eliminates per-frame Material.DisableKeyword(in LocalKeyword) -> Material.EnableKeyword(in LocalKeyword)
// thrashing inside all 12 Boss SpecialScene_*.Update() loops (up to 22 redundant native transitions/frame).
//
// Invariants:
// - Deferred disables are strictly scoped to GameScene::Update() (BeginScope / EndScope).
// - Any unmatched DisableKeyword is guaranteed to flush before GameScene::Update() returns
//   (prior to LateUpdate and rendering).
// - Unknown initial state NEVER silently cancels an EnableKeyword: first Disable->Enable executes
//   EnableKeyword once so asset-disabled keywords are guaranteed enabled.
// - IsKeywordEnabled flushes matching pending disables before querying Unity.
// - set_shader / GameScene::OnDestroy invalidate cached material state to prevent pointer reuse.
class MaterialKeywordGuard {
public:
    static constexpr size_t kMaxCommitted = 128;
    static constexpr size_t kMaxPending = 64;

    void Reset() {
        committed_count_ = 0;
        pending_count_ = 0;
        scope_depth_ = 0;
        tick_ = 0;
    }

    void BeginScope() {
        ++scope_depth_;
    }

    template <typename DisableFn>
    size_t EndScope(DisableFn&& call_disable) {
        if (scope_depth_ <= 0) {
            scope_depth_ = 0;
            return FlushAllPending(call_disable);
        }
        --scope_depth_;
        if (scope_depth_ == 0) {
            return FlushAllPending(call_disable);
        }
        return 0;
    }

    int ScopeDepth() const { return scope_depth_; }
    size_t PendingCount() const { return pending_count_; }
    size_t CommittedCount() const { return committed_count_; }

    template <typename DisableFn>
    KeywordAction OnDisableKeyword(void* mat_obj,
                                   uintptr_t native_mat,
                                   const LocalKeywordABI& kw,
                                   DisableFn&& call_disable) {
        if (!mat_obj || native_mat == 0) {
            call_disable(mat_obj, kw);
            return KeywordAction::Executed;
        }

        if (scope_depth_ <= 0) {
            // Outside GameScene::Update(): always execute natively so unrelated startup/menu/URP
            // materials are never cached across arbitrary scene lifetimes, while keeping any
            // already-tracked Boss material entry coherent.
            call_disable(mat_obj, kw);
            UpdateTrackedStateIfPresent(native_mat, kw.space_info, kw.index, KeywordState::Disabled);
            return KeywordAction::Executed;
        }

        KeywordState st = GetCommittedState(native_mat, kw.space_info, kw.index);
        if (st == KeywordState::Disabled) {
            // Already known disabled — no pending disable should exist, skip native call.
            return KeywordAction::SkippedRedundant;
        }

        // Inside GameScene::Update(): defer DisableKeyword until either EnableKeyword cancels it
        // or EndScope() flushes unmatched disables before rendering.
        if (FindPending(native_mat, kw.space_info, kw.index) < pending_count_) {
            return KeywordAction::SkippedRedundant;
        }
        if (pending_count_ >= kMaxPending) {
            FlushAllPending(call_disable);
        }
        pending_[pending_count_++] = PendingDisable{mat_obj, native_mat, kw};
        return KeywordAction::Deferred;
    }

    template <typename EnableFn>
    KeywordAction OnEnableKeyword(void* mat_obj,
                                  uintptr_t native_mat,
                                  const LocalKeywordABI& kw,
                                  EnableFn&& call_enable) {
        if (!mat_obj || native_mat == 0) {
            call_enable(mat_obj, kw);
            return KeywordAction::Executed;
        }

        if (scope_depth_ <= 0) {
            // Outside GameScene::Update(): pass through natively and keep tracked entries coherent.
            call_enable(mat_obj, kw);
            UpdateTrackedStateIfPresent(native_mat, kw.space_info, kw.index, KeywordState::Enabled);
            return KeywordAction::Executed;
        }

        size_t pidx = FindPending(native_mat, kw.space_info, kw.index);
        KeywordState st = GetCommittedState(native_mat, kw.space_info, kw.index);

        if (pidx < pending_count_) {
            ErasePending(pidx);
            if (st == KeywordState::Enabled) {
                // Keyword was already enabled, disabled in this frame's prologue, and re-enabled
                // immediately after: both transitions cancel out with 0 native calls!
                return KeywordAction::SkippedCancelled;
            }
            // State was Unknown (or somehow Disabled): execute EnableKeyword once to guarantee ON.
            call_enable(mat_obj, kw);
            SetCommittedState(native_mat, kw.space_info, kw.index, KeywordState::Enabled);
            return KeywordAction::ExecutedCancelledPending;
        }

        if (st == KeywordState::Enabled) {
            return KeywordAction::SkippedRedundant;
        }

        call_enable(mat_obj, kw);
        SetCommittedState(native_mat, kw.space_info, kw.index, KeywordState::Enabled);
        return KeywordAction::Executed;
    }

    // Flush a single pending disable (e.g. before Material.IsKeywordEnabled queries Unity).
    template <typename DisableFn>
    bool FlushKey(uintptr_t native_mat, uint64_t space_info, uint32_t index, DisableFn&& call_disable) {
        if (native_mat == 0) return false;
        size_t pidx = FindPending(native_mat, space_info, index);
        if (pidx >= pending_count_) return false;

        PendingDisable entry = pending_[pidx];
        ErasePending(pidx);
        call_disable(entry.mat_obj, entry.kw);
        SetCommittedState(entry.native_mat, entry.kw.space_info, entry.kw.index, KeywordState::Disabled);
        return true;
    }

    // Flush and invalidate all state for a Material (e.g. Material.set_shader).
    template <typename DisableFn>
    void InvalidateMaterial(uintptr_t native_mat, DisableFn&& call_disable) {
        if (native_mat == 0) return;

        // Flush any pending disables for this material first in insertion order.
        size_t i = 0;
        while (i < pending_count_) {
            if (pending_[i].native_mat == native_mat) {
                PendingDisable entry = pending_[i];
                ErasePending(i);
                call_disable(entry.mat_obj, entry.kw);
            } else {
                ++i;
            }
        }

        // Remove all committed entries for this material.
        size_t j = 0;
        while (j < committed_count_) {
            if (committed_[j].native_mat == native_mat) {
                committed_[j] = committed_[committed_count_ - 1];
                --committed_count_;
            } else {
                ++j;
            }
        }
    }

    template <typename DisableFn>
    size_t FlushAllPending(DisableFn&& call_disable) {
        size_t flushed = 0;
        // Copy out count/entries defensively in case a callback re-enters.
        while (pending_count_ > 0) {
            PendingDisable entry = pending_[0];
            ErasePending(0);
            call_disable(entry.mat_obj, entry.kw);
            SetCommittedState(entry.native_mat, entry.kw.space_info, entry.kw.index, KeywordState::Disabled);
            ++flushed;
        }
        return flushed;
    }

private:
    enum class KeywordState : uint8_t {
        Unknown = 0,
        Enabled = 1,
        Disabled = 2,
    };

    struct CommittedEntry {
        uintptr_t native_mat = 0;
        uint64_t space_info = 0;
        uint32_t index = 0;
        KeywordState state = KeywordState::Unknown;
        uint32_t last_tick = 0;
    };

    struct PendingDisable {
        void* mat_obj = nullptr;
        uintptr_t native_mat = 0;
        LocalKeywordABI kw{};
    };

    KeywordState GetCommittedState(uintptr_t native_mat, uint64_t space_info, uint32_t index) {
        for (size_t i = 0; i < committed_count_; ++i) {
            if (committed_[i].native_mat == native_mat &&
                committed_[i].space_info == space_info &&
                committed_[i].index == index) {
                committed_[i].last_tick = ++tick_;
                return committed_[i].state;
            }
        }
        return KeywordState::Unknown;
    }

    void UpdateTrackedStateIfPresent(uintptr_t native_mat, uint64_t space_info, uint32_t index, KeywordState st) {
        for (size_t i = 0; i < committed_count_; ++i) {
            if (committed_[i].native_mat == native_mat &&
                committed_[i].space_info == space_info &&
                committed_[i].index == index) {
                committed_[i].state = st;
                committed_[i].last_tick = ++tick_;
                return;
            }
        }
    }

    void SetCommittedState(uintptr_t native_mat, uint64_t space_info, uint32_t index, KeywordState st) {
        for (size_t i = 0; i < committed_count_; ++i) {
            if (committed_[i].native_mat == native_mat &&
                committed_[i].space_info == space_info &&
                committed_[i].index == index) {
                committed_[i].state = st;
                committed_[i].last_tick = ++tick_;
                return;
            }
        }
        size_t slot = committed_count_;
        if (committed_count_ < kMaxCommitted) {
            ++committed_count_;
        } else {
            // Evict least-recently-used slot (safe because Unknown always executes conservatively).
            slot = 0;
            uint32_t oldest = committed_[0].last_tick;
            for (size_t i = 1; i < kMaxCommitted; ++i) {
                if (committed_[i].last_tick < oldest) {
                    oldest = committed_[i].last_tick;
                    slot = i;
                }
            }
        }
        committed_[slot] = CommittedEntry{native_mat, space_info, index, st, ++tick_};
    }

    size_t FindPending(uintptr_t native_mat, uint64_t space_info, uint32_t index) const {
        for (size_t i = 0; i < pending_count_; ++i) {
            if (pending_[i].native_mat == native_mat &&
                pending_[i].kw.space_info == space_info &&
                pending_[i].kw.index == index) {
                return i;
            }
        }
        return pending_count_;
    }

    void ErasePending(size_t idx) {
        if (idx >= pending_count_) return;
        for (size_t i = idx + 1; i < pending_count_; ++i) {
            pending_[i - 1] = pending_[i];
        }
        --pending_count_;
    }

    CommittedEntry committed_[kMaxCommitted]{};
    size_t committed_count_ = 0;
    PendingDisable pending_[kMaxPending]{};
    size_t pending_count_ = 0;
    int scope_depth_ = 0;
    uint32_t tick_ = 0;
};

} // namespace mousefix
