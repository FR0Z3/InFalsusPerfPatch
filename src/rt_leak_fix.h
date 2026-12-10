#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace mousefix {

// Dynamically reflected list of UnityEngine.RenderTexture instance field offsets on a
// target class (e.g. C2DVideoPlayer, GenericMeshVideoPlayer, JudgementLineMeshEffect).
// Zero hardcoded offsets and zero obfuscated field names.
struct RenderTextureFieldList {
    static constexpr size_t kMaxFields = 8;

    int32_t offsets[kMaxFields]{};
    size_t count = 0;

    bool IsValid() const { return count > 0; }

    bool AddOffset(int32_t offset) {
        if (offset < 0 || count >= kMaxFields) return false;
        for (size_t i = 0; i < count; ++i) {
            if (offsets[i] == offset) return false;
        }
        offsets[count++] = offset;
        return true;
    }
};

struct RenderTextureSnapshot {
    struct Slot {
        int32_t offset = -1;
        void* ptr = nullptr;
    };

    Slot slots[RenderTextureFieldList::kMaxFields]{};
    size_t count = 0;
};

// Captures non-null RenderTexture pointers BEFORE the vanilla OnDestroy/OnDisable method runs
// (because vanilla code calls rt.Release() and immediately overwrites the field with null
// without calling UnityEngine.Object.Destroy(rt)).
inline RenderTextureSnapshot CaptureRenderTextureFields(const void* instance,
                                                        const RenderTextureFieldList& fields) {
    RenderTextureSnapshot snap{};
    if (!instance || !fields.IsValid()) {
        return snap;
    }
    const auto* base = reinterpret_cast<const uint8_t*>(instance);
    for (size_t i = 0; i < fields.count; ++i) {
        void* rtPtr = nullptr;
        std::memcpy(&rtPtr, base + fields.offsets[i], sizeof(rtPtr));
        if (rtPtr != nullptr) {
            snap.slots[snap.count++] = RenderTextureSnapshot::Slot{fields.offsets[i], rtPtr};
        }
    }
    return snap;
}

// Destroys any captured RenderTexture objects that vanilla OnDestroy/OnDisable released
// (nulled out or replaced on the owner instance) yet forgot to pass to Object.Destroy().
//
// Safety invariants:
//   1. If vanilla code did NOT clear/replace the field (e.g. early return), we NEVER touch it.
//   2. Duplicate pointers within the same snapshot are destroyed at most once.
//   3. Forward-compatible: if a future game patch calls Object.Destroy(rt) itself,
//      isAlive(rt) returns false (m_CachedPtr == nullptr) and this becomes a no-op.
template <typename FnIsAlive, typename FnDestroy>
size_t DestroyLeakedRenderTextures(const void* instance,
                                   const RenderTextureSnapshot& snap,
                                   FnIsAlive&& isAlive,
                                   FnDestroy&& onDestroy) {
    if (!instance || snap.count == 0) {
        return 0;
    }

    const auto* base = reinterpret_cast<const uint8_t*>(instance);
    void* destroyedPtrs[RenderTextureFieldList::kMaxFields]{};
    size_t destroyedCount = 0;

    for (size_t i = 0; i < snap.count; ++i) {
        const auto& slot = snap.slots[i];
        if (!slot.ptr || slot.offset < 0) continue;

        // Verify vanilla actually dropped ownership of this pointer
        void* currentPtr = nullptr;
        std::memcpy(&currentPtr, base + slot.offset, sizeof(currentPtr));
        if (currentPtr == slot.ptr) {
            continue;
        }

        // Deduplicate within snapshot
        bool alreadyHandled = false;
        for (size_t j = 0; j < destroyedCount; ++j) {
            if (destroyedPtrs[j] == slot.ptr) {
                alreadyHandled = true;
                break;
            }
        }
        if (alreadyHandled) continue;

        if (isAlive(slot.ptr)) {
            onDestroy(slot.ptr);
            destroyedPtrs[destroyedCount++] = slot.ptr;
        }
    }

    return destroyedCount;
}

} // namespace mousefix
