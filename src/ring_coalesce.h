#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace mousefix {

// Dynamically reflected unboxed layout of an InputEvent element.
// Zero hardcoded struct size, field offsets, or enum integer constants.
struct InputEventLayout {
    uint32_t stride = 0;            // bytes per array element (il2cpp_class_array_element_size)
    int32_t offTargetDevice = -1;   // void*
    int32_t offStopwatchTime = -1;  // double
    int32_t offEventType = -1;      // int32_t
    int32_t offPosX = -1;           // float (Vector2Value.x)
    int32_t offPosY = -1;           // float (Vector2Value.y)
    int32_t offDeltaX = -1;         // float (DeltaVector2Value.x)
    int32_t offDeltaY = -1;         // float (DeltaVector2Value.y)
    int32_t offIsReplayed = -1;     // uint8_t
    int32_t mousePositionType = -1; // reflected InputEventType.MousePosition enum value

    bool IsValid() const {
        if (stride == 0 || mousePositionType < 0) return false;
        auto fits = [this](int32_t off, size_t sz) {
            return off >= 0 && static_cast<uint64_t>(off) + sz <= stride;
        };
        return fits(offTargetDevice, sizeof(void*)) &&
               fits(offStopwatchTime, sizeof(double)) &&
               fits(offEventType, sizeof(int32_t)) &&
               fits(offPosX, sizeof(float)) &&
               fits(offPosY, sizeof(float)) &&
               fits(offDeltaX, sizeof(float)) &&
               fits(offDeltaY, sizeof(float)) &&
               fits(offIsReplayed, sizeof(uint8_t));
    }
};

namespace detail {

template <typename T>
inline T ReadField(const uint8_t* elem, int32_t offset) {
    T val{};
    std::memcpy(&val, elem + offset, sizeof(T));
    return val;
}

template <typename T>
inline void WriteField(uint8_t* elem, int32_t offset, T val) {
    std::memcpy(elem + offset, &val, sizeof(T));
}

} // namespace detail

// Coalesces consecutive non-replayed MousePosition events from the same device in-place
// inside a power-of-two ring buffer [readIndex .. writeIndex) using a dynamically reflected
// element layout (arbitrary stride & field offsets).
//
// Parameters:
//   itemsBytes    : pointer to element 0 of the ring buffer backing array
//   capacity      : backing array length (must be a power of 2, >= 2)
//   readIndex     : current read cursor in [0, capacity)
//   writeIndex    : [in/out] current write cursor in [0, capacity)
//   layout        : dynamically reflected InputEventLayout
//   minIntervalSec:
//       < 0.0  -> merge ALL adjacent MousePosition events (menu full coalescing)
//       == 0.0 -> do not merge (no-op)
//       > 0.0  -> merge adjacent MousePosition events whose timestamp delta from bucket start < minIntervalSec
//
// Returns the number of eliminated (merged) events.
inline uint32_t CoalesceRingBufferMouseMoves(uint8_t* itemsBytes,
                                             uint32_t capacity,
                                             int32_t readIndex,
                                             int32_t& writeIndex,
                                             const InputEventLayout& layout,
                                             double minIntervalSec) {
    if (!itemsBytes || !layout.IsValid() || capacity < 2 || (capacity & (capacity - 1)) != 0) {
        return 0;
    }
    if (minIntervalSec == 0.0) {
        return 0;
    }

    const uint32_t mask = capacity - 1;
    const uint32_t r = static_cast<uint32_t>(readIndex) & mask;
    const uint32_t w = static_cast<uint32_t>(writeIndex) & mask;
    const uint32_t count = (w - r) & mask;
    if (count <= 1) {
        return 0;
    }

    const size_t stride = layout.stride;
    uint32_t outCount = 0;
    uint32_t merged = 0;
    double bucketStartTime = 0.0;

    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t srcSlot = (r + i) & mask;
        const uint8_t* cur = itemsBytes + static_cast<size_t>(srcSlot) * stride;

        const int32_t curType = detail::ReadField<int32_t>(cur, layout.offEventType);
        const uint8_t curReplayed = detail::ReadField<uint8_t>(cur, layout.offIsReplayed);
        const double curTime = detail::ReadField<double>(cur, layout.offStopwatchTime);

        if (outCount > 0 &&
            curType == layout.mousePositionType &&
            curReplayed == 0) {
            const uint32_t prevSlot = (r + outCount - 1) & mask;
            uint8_t* prev = itemsBytes + static_cast<size_t>(prevSlot) * stride;

            const int32_t prevType = detail::ReadField<int32_t>(prev, layout.offEventType);
            const uint8_t prevReplayed = detail::ReadField<uint8_t>(prev, layout.offIsReplayed);
            void* prevDev = detail::ReadField<void*>(prev, layout.offTargetDevice);
            void* curDev = detail::ReadField<void*>(cur, layout.offTargetDevice);

            if (prevType == layout.mousePositionType &&
                prevReplayed == 0 &&
                prevDev == curDev) {
                bool shouldMerge = false;
                if (minIntervalSec < 0.0) {
                    shouldMerge = true;
                } else {
                    const double dt = curTime - bucketStartTime;
                    if (dt >= 0.0 && dt < minIntervalSec) {
                        shouldMerge = true;
                    }
                }

                if (shouldMerge) {
                    const float curPosX = detail::ReadField<float>(cur, layout.offPosX);
                    const float curPosY = detail::ReadField<float>(cur, layout.offPosY);
                    const float curDx = detail::ReadField<float>(cur, layout.offDeltaX);
                    const float curDy = detail::ReadField<float>(cur, layout.offDeltaY);
                    const float prevDx = detail::ReadField<float>(prev, layout.offDeltaX);
                    const float prevDy = detail::ReadField<float>(prev, layout.offDeltaY);

                    detail::WriteField<float>(prev, layout.offPosX, curPosX);
                    detail::WriteField<float>(prev, layout.offPosY, curPosY);
                    detail::WriteField<float>(prev, layout.offDeltaX, prevDx + curDx);
                    detail::WriteField<float>(prev, layout.offDeltaY, prevDy + curDy);
                    detail::WriteField<double>(prev, layout.offStopwatchTime, curTime);
                    ++merged;
                    continue;
                }
            }
        }

        const uint32_t dstSlot = (r + outCount) & mask;
        if (dstSlot != srcSlot) {
            uint8_t* dst = itemsBytes + static_cast<size_t>(dstSlot) * stride;
            std::memcpy(dst, cur, stride);
        }
        bucketStartTime = curTime;
        ++outCount;
    }

    if (merged > 0) {
        writeIndex = static_cast<int32_t>((r + outCount) & mask);
    }
    return merged;
}

} // namespace mousefix
