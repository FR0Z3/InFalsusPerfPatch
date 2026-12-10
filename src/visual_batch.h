#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace mousefix {

// Exact 12-byte layout of UnityEngine.Vector3
struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    bool BitEquals(const Vec3& other) const {
        return std::memcmp(this, &other, sizeof(Vec3)) == 0;
    }
};
static_assert(sizeof(Vec3) == 12, "UnityEngine.Vector3 must be 12 bytes");

// Exact 16-byte layout of UnityEngine.Color
struct Color4 {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;

    bool BitEquals(const Color4& other) const {
        return std::memcmp(this, &other, sizeof(Color4)) == 0;
    }
};
static_assert(sizeof(Color4) == 16, "UnityEngine.Color must be 16 bytes");

// Fixed-capacity, zero-allocation per-frame visual setter coalescer.
// Buffers redundant Transform.localPosition and Material shader property writes
// triggered on every raw mouse packet inside InputManager.Update() during locked-cursor
// gameplay, then flushes the final value for each target object once before rendering.
//
// Read-after-write coherence: if gameplay reads Transform.position on a dirty Transform
// (e.g. SetGhostCursorPos), FlushSingleLocalPos flushes just that Transform beforehand
// while keeping all other Transforms/Materials batched.
//
// Zero effect on gameplay judgment: never modifies input events, timestamps, or game state.
class VisualBatch {
public:
    static constexpr size_t kMaxTransformEntries = 16;
    static constexpr size_t kMaxMatFloatEntries = 32;
    static constexpr size_t kMaxMatTexOffsetEntries = 16;
    static constexpr size_t kMaxMatColorEntries = 16;
    static constexpr size_t kMaxCompTransformEntries = 16;

    struct CompTransformEntry {
        void* component = nullptr;
        void* transform = nullptr;
    };

    struct TransformEntry {
        void* transform = nullptr;
        Vec3 pos{};
        Vec3 worldPos{};
        void* method = nullptr;
        bool dirty = false;
        bool hasWorldPos = false;
    };

    struct MatFloatEntry {
        void* material = nullptr;
        int32_t nameId = 0;
        float value = 0.0f;
        void* method = nullptr;
    };

    struct MatTexOffsetEntry {
        void* material = nullptr;
        int32_t nameId = 0;
        uint64_t vec2Packed = 0;
        void* method = nullptr;
    };

    struct MatColorEntry {
        void* material = nullptr;
        Color4 color{};
        void* method = nullptr;
    };

    bool Empty() const {
        return transformCount_ == 0 && matFloatCount_ == 0 &&
               matTexOffsetCount_ == 0 && matColorCount_ == 0;
    }

    void Clear() {
        transformCount_ = 0;
        matFloatCount_ = 0;
        matTexOffsetCount_ = 0;
        matColorCount_ = 0;
        compTransformCount_ = 0;
    }

    // Per-frame read-only Component -> Transform cache (cleared at end of each InputManager.Update).
    bool TryGetComponentTransform(void* component, void*& outTransform) const {
        if (!component) return false;
        for (size_t i = 0; i < compTransformCount_; ++i) {
            if (compTransforms_[i].component == component) {
                outTransform = compTransforms_[i].transform;
                return true;
            }
        }
        return false;
    }

    void CacheComponentTransform(void* component, void* transform) {
        if (!component || !transform) return;
        for (size_t i = 0; i < compTransformCount_; ++i) {
            if (compTransforms_[i].component == component) {
                compTransforms_[i].transform = transform;
                return;
            }
        }
        if (compTransformCount_ < kMaxCompTransformEntries) {
            compTransforms_[compTransformCount_++] = CompTransformEntry{component, transform};
        }
    }

    // Lookup cached localPosition (avoids redundant native Transform::get_localPosition icall).
    bool TryGetLocalPos(void* transform, Vec3& outPos) const {
        if (!transform) return false;
        for (size_t i = 0; i < transformCount_; ++i) {
            if (transforms_[i].transform == transform) {
                outPos = transforms_[i].pos;
                return true;
            }
        }
        return false;
    }

    // Lookup cached clean world position (valid only when transform is not dirty and no
    // transform in the batch was mutated since the world position was sampled).
    bool TryGetWorldPos(void* transform, Vec3& outWorldPos) const {
        if (!transform) return false;
        for (size_t i = 0; i < transformCount_; ++i) {
            if (transforms_[i].transform == transform) {
                if (!transforms_[i].dirty && transforms_[i].hasWorldPos) {
                    outWorldPos = transforms_[i].worldPos;
                    return true;
                }
                return false;
            }
        }
        return false;
    }

    // Cache a freshly read clean localPosition from Unity (not dirty until mutated).
    void CacheCleanLocalPos(void* transform, const Vec3& pos) {
        if (!transform) return;
        for (size_t i = 0; i < transformCount_; ++i) {
            if (transforms_[i].transform == transform) {
                if (!transforms_[i].dirty) {
                    transforms_[i].pos = pos;
                }
                return;
            }
        }
        if (transformCount_ < kMaxTransformEntries) {
            transforms_[transformCount_++] = TransformEntry{transform, pos, Vec3{}, nullptr, false, false};
        }
    }

    // Cache a freshly read clean world position from Unity (only when not dirty).
    void CacheCleanWorldPos(void* transform, const Vec3& worldPos) {
        if (!transform) return;
        for (size_t i = 0; i < transformCount_; ++i) {
            if (transforms_[i].transform == transform) {
                if (!transforms_[i].dirty) {
                    transforms_[i].worldPos = worldPos;
                    transforms_[i].hasWorldPos = true;
                }
                return;
            }
        }
        // Only attach worldPos to an already-tracked transform entry so we never
        // fabricate a fake localPos (0,0,0) for an untracked transform.
    }

    // Flush a single dirty transform's deferred localPosition before a world-space read
    // (e.g. Transform::get_position). Keeps the clean localPosition cached and leaves
    // all other transforms/materials batched.
    template <typename FnSetPos>
    bool FlushSingleLocalPos(void* transform, FnSetPos&& onSetPos) {
        if (!transform) return false;
        for (size_t i = 0; i < transformCount_; ++i) {
            if (transforms_[i].transform == transform) {
                if (!transforms_[i].dirty) {
                    return false;
                }
                const Vec3 pos = transforms_[i].pos;
                void* method = transforms_[i].method;
                transforms_[i].dirty = false;
                transforms_[i].hasWorldPos = false;
                onSetPos(transform, pos, method);
                return true;
            }
        }
        return false;
    }

    // Defer a Transform::set_localPosition call.
    // Returns true if absorbed into batch (caller must NOT call Unity now).
    // Returns false if batch is full (caller must pass through to Unity directly).
    // Sets `eliminated` to true when this write overwrote a prior pending write or matched
    // an already-known identical value (i.e., saved a native Unity icall).
    bool DeferSetLocalPos(void* transform, const Vec3& pos, bool& eliminated, void* method = nullptr) {
        eliminated = false;
        if (!transform) return false;
        for (size_t i = 0; i < transformCount_; ++i) {
            if (transforms_[i].transform == transform) {
                if (transforms_[i].pos.BitEquals(pos)) {
                    eliminated = true;
                    return true;
                }
                if (transforms_[i].dirty) {
                    eliminated = true;
                }
                InvalidateAllWorldPos();
                transforms_[i].pos = pos;
                transforms_[i].method = method;
                transforms_[i].dirty = true;
                return true;
            }
        }
        if (transformCount_ < kMaxTransformEntries) {
            InvalidateAllWorldPos();
            transforms_[transformCount_++] = TransformEntry{transform, pos, Vec3{}, method, true, false};
            return true;
        }
        InvalidateAllWorldPos();
        return false;
    }

    // Defer a Material::SetFloat(int nameId, float value) call.
    bool DeferSetMatFloat(void* material, int32_t nameId, float value, bool& eliminated, void* method = nullptr) {
        eliminated = false;
        if (!material) return false;
        for (size_t i = 0; i < matFloatCount_; ++i) {
            if (matFloats_[i].material == material && matFloats_[i].nameId == nameId) {
                matFloats_[i].value = value;
                matFloats_[i].method = method;
                eliminated = true;
                return true;
            }
        }
        if (matFloatCount_ < kMaxMatFloatEntries) {
            matFloats_[matFloatCount_++] = MatFloatEntry{material, nameId, value, method};
            return true;
        }
        return false;
    }

    // Defer a Material::SetTextureOffset(int nameId, Vector2 value) call.
    bool DeferSetMatTexOffset(void* material, int32_t nameId, uint64_t vec2Packed, bool& eliminated, void* method = nullptr) {
        eliminated = false;
        if (!material) return false;
        for (size_t i = 0; i < matTexOffsetCount_; ++i) {
            if (matTexOffsets_[i].material == material && matTexOffsets_[i].nameId == nameId) {
                matTexOffsets_[i].vec2Packed = vec2Packed;
                matTexOffsets_[i].method = method;
                eliminated = true;
                return true;
            }
        }
        if (matTexOffsetCount_ < kMaxMatTexOffsetEntries) {
            matTexOffsets_[matTexOffsetCount_++] = MatTexOffsetEntry{material, nameId, vec2Packed, method};
            return true;
        }
        return false;
    }

    // Defer a Material::set_color(Color value) call.
    bool DeferSetMatColor(void* material, const Color4& color, bool& eliminated, void* method = nullptr) {
        eliminated = false;
        if (!material) return false;
        for (size_t i = 0; i < matColorCount_; ++i) {
            if (matColors_[i].material == material) {
                matColors_[i].color = color;
                matColors_[i].method = method;
                eliminated = true;
                return true;
            }
        }
        if (matColorCount_ < kMaxMatColorEntries) {
            matColors_[matColorCount_++] = MatColorEntry{material, color, method};
            return true;
        }
        return false;
    }

    // Flush all dirty/deferred entries once, resetting internal state before invoking callbacks.
    template <typename FnSetPos, typename FnSetFloat, typename FnSetTexOffset, typename FnSetColor>
    void Flush(FnSetPos&& onSetPos,
               FnSetFloat&& onSetFloat,
               FnSetTexOffset&& onSetTexOffset,
               FnSetColor&& onSetColor) {
        if (Empty()) return;
        const VisualBatch snapshot = *this;
        Clear();

        for (size_t i = 0; i < snapshot.transformCount_; ++i) {
            if (snapshot.transforms_[i].dirty) {
                onSetPos(snapshot.transforms_[i].transform,
                         snapshot.transforms_[i].pos,
                         snapshot.transforms_[i].method);
            }
        }
        for (size_t i = 0; i < snapshot.matFloatCount_; ++i) {
            onSetFloat(snapshot.matFloats_[i].material,
                       snapshot.matFloats_[i].nameId,
                       snapshot.matFloats_[i].value,
                       snapshot.matFloats_[i].method);
        }
        for (size_t i = 0; i < snapshot.matTexOffsetCount_; ++i) {
            onSetTexOffset(snapshot.matTexOffsets_[i].material,
                           snapshot.matTexOffsets_[i].nameId,
                           snapshot.matTexOffsets_[i].vec2Packed,
                           snapshot.matTexOffsets_[i].method);
        }
        for (size_t i = 0; i < snapshot.matColorCount_; ++i) {
            onSetColor(snapshot.matColors_[i].material,
                       snapshot.matColors_[i].color,
                       snapshot.matColors_[i].method);
        }
    }

private:
    void InvalidateAllWorldPos() {
        for (size_t i = 0; i < transformCount_; ++i) {
            transforms_[i].hasWorldPos = false;
        }
    }

    TransformEntry transforms_[kMaxTransformEntries]{};
    size_t transformCount_ = 0;

    MatFloatEntry matFloats_[kMaxMatFloatEntries]{};
    size_t matFloatCount_ = 0;

    MatTexOffsetEntry matTexOffsets_[kMaxMatTexOffsetEntries]{};
    size_t matTexOffsetCount_ = 0;

    MatColorEntry matColors_[kMaxMatColorEntries]{};
    size_t matColorCount_ = 0;

    CompTransformEntry compTransforms_[kMaxCompTransformEntries]{};
    size_t compTransformCount_ = 0;
};

} // namespace mousefix
