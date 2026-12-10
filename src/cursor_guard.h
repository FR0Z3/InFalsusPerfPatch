#pragma once

#include <cstdint>

namespace mousefix {

// Focus-aware global deduplication guard for UnityEngine.Cursor.set_visible / set_lockState.
// Deduplicates redundant OS cursor calls across the entire process (including StoryScene and
// coroutines outside InputManager.Update), while always forcing a single pass-through whenever
// Application.isFocused transitions (e.g. Alt-Tab or overlays such as BongoCat) so OS cursor
// state can never desync from Unity's cached state.
class CursorDedupGuard {
public:
    void OnFocusSample(int focused) {
        if (focused < 0) return;
        if (lastFocused_ >= 0 && focused != lastFocused_) {
            forcePassVisible_ = true;
            forcePassLockState_ = true;
        }
        lastFocused_ = focused;
    }

    void ForceNextPassThrough() {
        forcePassVisible_ = true;
        forcePassLockState_ = true;
    }

    bool ShouldSkipSetVisible(bool currentVisible, bool desiredVisible) {
        if (forcePassVisible_) {
            forcePassVisible_ = false;
            return false;
        }
        return currentVisible == desiredVisible;
    }

    bool ShouldSkipSetLockState(int32_t currentLockState, int32_t desiredLockState) {
        if (forcePassLockState_) {
            forcePassLockState_ = false;
            return false;
        }
        return currentLockState == desiredLockState;
    }

    void Reset() {
        lastFocused_ = -1;
        forcePassVisible_ = false;
        forcePassLockState_ = false;
    }

private:
    int lastFocused_ = -1;
    bool forcePassVisible_ = false;
    bool forcePassLockState_ = false;
};

} // namespace mousefix
