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

// Fixed-capacity, zero-allocation per-frame visual setter coalescer.
// Buffers redundant Transform.localPosition and Material shader property writes
// triggered on every raw mouse packet inside InputManager.Update() during locked-cursor
// gameplay, then flushes the final value for each target object once before rendering.
//
// Zero effect on gameplay judgment: never modifies input events, timestamps, or game state.
class VisualBatch {
public:
    static constexpr size_t kMaxTransformEntries = 16;
    static constexpr size_t kMaxMatFloatEntries = 32;
    static constexpr size_t kMaxMatTexOffsetEntries = 16;

    struct TransformEntry {
        void* transform = nullptr;
        Vec3 pos{};
        void* method = nullptr;
        bool dirty = false;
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

    bool Empty() const {
        return transformCount_ == 0 && matFloatCount_ == 0 && matTexOffsetCount_ == 0;
    }

    void Clear() {
        transformCount_ = 0;
        matFloatCount_ = 0;
        matTexOffsetCount_ = 0;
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
            transforms_[transformCount_++] = TransformEntry{transform, pos, nullptr, false};
        }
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
                transforms_[i].pos = pos;
                transforms_[i].method = method;
                transforms_[i].dirty = true;
                return true;
            }
        }
        if (transformCount_ < kMaxTransformEntries) {
            transforms_[transformCount_++] = TransformEntry{transform, pos, method, true};
            return true;
        }
        return false;
    }

    // Defer a Material::SetFloatImpl(material, nameId, value) call.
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

    // Defer a Material::SetTextureOffsetImpl(material, nameId, vec2Packed) call.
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

    // Flush all dirty/deferred entries once, resetting internal state before invoking callbacks.
    template <typename FnSetPos, typename FnSetFloat, typename FnSetTexOffset>
    void Flush(FnSetPos&& onSetPos, FnSetFloat&& onSetFloat, FnSetTexOffset&& onSetTexOffset) {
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
    }

private:
    TransformEntry transforms_[kMaxTransformEntries]{};
    size_t transformCount_ = 0;

    MatFloatEntry matFloats_[kMaxMatFloatEntries]{};
    size_t matFloatCount_ = 0;

    MatTexOffsetEntry matTexOffsets_[kMaxMatTexOffsetEntries]{};
    size_t matTexOffsetCount_ = 0;
};

} // namespace mousefix
