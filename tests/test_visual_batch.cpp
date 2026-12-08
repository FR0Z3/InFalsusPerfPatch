#include "visual_batch.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using mousefix::Color4;
using mousefix::Vec3;
using mousefix::VisualBatch;

namespace {

void Expect(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
        std::exit(1);
    }
}

#define CHECK(expr) Expect((expr), #expr, __LINE__)

uint64_t PackVec2(float x, float y) {
    uint32_t ux = 0, uy = 0;
    std::memcpy(&ux, &x, sizeof(ux));
    std::memcpy(&uy, &y, sizeof(uy));
    return static_cast<uint64_t>(ux) | (static_cast<uint64_t>(uy) << 32);
}

void TestTransformCoalesceAndReadBack() {
    VisualBatch batch;
    void* tSky = reinterpret_cast<void*>(0x1001);
    void* tGhost = reinterpret_cast<void*>(0x1002);

    // Initial read from Unity cached as clean
    batch.CacheCleanLocalPos(tSky, Vec3{0.0f, 1.5f, 2.0f});
    Vec3 got{};
    CHECK(batch.TryGetLocalPos(tSky, got));
    CHECK(got.BitEquals(Vec3{0.0f, 1.5f, 2.0f}));

    // Stationary replay writing identical value -> eliminated and stays clean (no flush needed!)
    bool elim = false;
    CHECK(batch.DeferSetLocalPos(tSky, Vec3{0.0f, 1.5f, 2.0f}, elim));
    CHECK(elim == true);

    int posFlushes = 0;
    batch.Flush(
        [&](void*, const Vec3&, void*) { ++posFlushes; },
        [](void*, int32_t, float, void*) {},
        [](void*, int32_t, uint64_t, void*) {},
        [](void*, const Color4&, void*) {});
    CHECK(posFlushes == 0);
    CHECK(batch.Empty());

    // Simulate 133 high-Hz packets moving both cursors
    void* fakeMethod = reinterpret_cast<void*>(0xBEEF);
    batch.CacheCleanLocalPos(tSky, Vec3{0.0f, 1.5f, 2.0f});
    batch.CacheCleanLocalPos(tGhost, Vec3{0.0f, 1.5f, 2.0f});
    int elimCount = 0;
    for (int i = 1; i <= 133; ++i) {
        CHECK(batch.TryGetLocalPos(tSky, got));
        CHECK(batch.DeferSetLocalPos(tSky, Vec3{static_cast<float>(i), got.y, got.z}, elim, fakeMethod));
        if (elim) ++elimCount;
        CHECK(batch.TryGetLocalPos(tGhost, got));
        CHECK(batch.DeferSetLocalPos(tGhost, Vec3{static_cast<float>(i) * 0.5f, got.y, got.z}, elim, fakeMethod));
        if (elim) ++elimCount;
    }
    CHECK(elimCount == 264); // 132 coalesced writes per transform

    struct PosRec { void* t; Vec3 p; void* m; };
    std::vector<PosRec> flushedPos;
    batch.Flush(
        [&](void* t, const Vec3& p, void* m) { flushedPos.push_back({t, p, m}); },
        [](void*, int32_t, float, void*) {},
        [](void*, int32_t, uint64_t, void*) {},
        [](void*, const Color4&, void*) {});

    CHECK(batch.Empty());
    CHECK(flushedPos.size() == 2);
    CHECK(flushedPos[0].t == tSky && flushedPos[0].p.BitEquals(Vec3{133.0f, 1.5f, 2.0f}) && flushedPos[0].m == fakeMethod);
    CHECK(flushedPos[1].t == tGhost && flushedPos[1].p.BitEquals(Vec3{66.5f, 1.5f, 2.0f}) && flushedPos[1].m == fakeMethod);
}

void TestMaterialFloatAndTexOffsetCoalesce() {
    VisualBatch batch;
    void* matA = reinterpret_cast<void*>(0x2001);
    void* matB = reinterpret_cast<void*>(0x2002);

    bool elim = false;
    int elimFloat = 0;
    int elimTex = 0;
    for (int i = 0; i < 50; ++i) {
        CHECK(batch.DeferSetMatFloat(matA, 10, static_cast<float>(i), elim));
        if (elim) ++elimFloat;
        CHECK(batch.DeferSetMatFloat(matA, 20, static_cast<float>(i) * 2.0f, elim));
        if (elim) ++elimFloat;
        CHECK(batch.DeferSetMatFloat(matB, 10, static_cast<float>(i) * -1.0f, elim));
        if (elim) ++elimFloat;

        CHECK(batch.DeferSetMatTexOffset(matA, 100, PackVec2(static_cast<float>(i), 0.25f), elim));
        if (elim) ++elimTex;
        CHECK(batch.DeferSetMatTexOffset(matA, 200, PackVec2(0.0f, static_cast<float>(i)), elim));
        if (elim) ++elimTex;
    }
    CHECK(elimFloat == 49 * 3);
    CHECK(elimTex == 49 * 2);

    struct FRec { void* m; int32_t id; float v; };
    struct TRec { void* m; int32_t id; uint64_t v; };
    std::vector<FRec> fOut;
    std::vector<TRec> tOut;
    batch.Flush(
        [](void*, const Vec3&, void*) {},
        [&](void* m, int32_t id, float v, void*) { fOut.push_back({m, id, v}); },
        [&](void* m, int32_t id, uint64_t v, void*) { tOut.push_back({m, id, v}); },
        [](void*, const Color4&, void*) {});

    CHECK(batch.Empty());
    CHECK(fOut.size() == 3);
    CHECK(fOut[0].m == matA && fOut[0].id == 10 && fOut[0].v == 49.0f);
    CHECK(fOut[1].m == matA && fOut[1].id == 20 && fOut[1].v == 98.0f);
    CHECK(fOut[2].m == matB && fOut[2].id == 10 && fOut[2].v == -49.0f);

    CHECK(tOut.size() == 2);
    CHECK(tOut[0].m == matA && tOut[0].id == 100 && tOut[0].v == PackVec2(49.0f, 0.25f));
    CHECK(tOut[1].m == matA && tOut[1].id == 200 && tOut[1].v == PackVec2(0.0f, 49.0f));
}

void TestOverflowFallsThroughCleanly() {
    VisualBatch batch;
    bool elim = false;
    for (size_t i = 0; i < VisualBatch::kMaxTransformEntries; ++i) {
        void* t = reinterpret_cast<void*>(0x3000 + i * 8);
        CHECK(batch.DeferSetLocalPos(t, Vec3{static_cast<float>(i), 0.0f, 0.0f}, elim));
        CHECK(!elim);
    }
    // Existing entry still coalesces even when full
    CHECK(batch.DeferSetLocalPos(reinterpret_cast<void*>(0x3000), Vec3{99.0f, 0.0f, 0.0f}, elim));
    CHECK(elim);

    // New entry beyond capacity returns false so caller passes through to Unity
    CHECK(!batch.DeferSetLocalPos(reinterpret_cast<void*>(0x9999), Vec3{1.0f, 2.0f, 3.0f}, elim));
    CHECK(!elim);

    // Null pointers safely rejected
    CHECK(!batch.DeferSetLocalPos(nullptr, Vec3{0, 0, 0}, elim));
    CHECK(!batch.DeferSetMatFloat(nullptr, 1, 1.0f, elim));
    CHECK(!batch.DeferSetMatTexOffset(nullptr, 1, 0, elim));
    CHECK(!batch.DeferSetMatColor(nullptr, Color4{1, 1, 1, 1}, elim));
}

void TestSetGhostCursorPosReadAfterWriteCoherency() {
    VisualBatch batch;
    void* tGhostA = reinterpret_cast<void*>(0x4001);
    void* tGhostB = reinterpret_cast<void*>(0x4002);
    void* tSky = reinterpret_cast<void*>(0x4003);

    // Simulated Unity native state with non-trivial parent transform (scale=2, offset=+10 on X)
    Vec3 nativeLocalA{0.0f, 1.0f, 2.0f};
    Vec3 nativeLocalB{10.5f, 1.0f, 2.0f};
    Vec3 nativeLocalSky{0.0f, 3.0f, 4.0f};
    auto toWorldA = [&]() { return Vec3{nativeLocalA.x * 2.0f + 10.0f, nativeLocalA.y, nativeLocalA.z}; };

    int nativeSetA = 0, nativeSetB = 0, nativeSetSky = 0, nativeGetWorldA = 0;
    auto applyNativeSet = [&](void* tr, const Vec3& p, void*) {
        if (tr == tGhostA) { nativeLocalA = p; ++nativeSetA; }
        else if (tr == tGhostB) { nativeLocalB = p; ++nativeSetB; }
        else if (tr == tSky) { nativeLocalSky = p; ++nativeSetSky; }
    };

    // Simulate 133 raw mouse packets in one frame matching SetGhostCursorPos + SetSkyCursorPos
    bool elim = false;
    for (int i = 1; i <= 133; ++i) {
        Vec3 curA{}, curB{}, curSky{};
        if (!batch.TryGetLocalPos(tGhostA, curA)) { curA = nativeLocalA; batch.CacheCleanLocalPos(tGhostA, curA); }
        if (!batch.TryGetLocalPos(tGhostB, curB)) { curB = nativeLocalB; batch.CacheCleanLocalPos(tGhostB, curB); }

        // SetGhostCursorPos writes ghostA.localPosition, then reads ghostA.position!
        CHECK(batch.DeferSetLocalPos(tGhostA, Vec3{static_cast<float>(i), curA.y, curA.z}, elim));

        Vec3 worldA{};
        if (!batch.TryGetWorldPos(tGhostA, worldA)) {
            batch.FlushSingleLocalPos(tGhostA, applyNativeSet);
            worldA = toWorldA();
            ++nativeGetWorldA;
            batch.CacheCleanWorldPos(tGhostA, worldA);
        }
        // Must NEVER lag by 1 frame: worldA.x must reflect packet i immediately!
        CHECK(worldA.BitEquals(Vec3{static_cast<float>(i) * 2.0f + 10.0f, 1.0f, 2.0f}));

        // Set ghostB from fresh worldA.x + 0.5f, and SkyCursor independently
        CHECK(batch.DeferSetLocalPos(tGhostB, Vec3{worldA.x + 0.5f, curB.y, curB.z}, elim));
        if (!batch.TryGetLocalPos(tSky, curSky)) { curSky = nativeLocalSky; batch.CacheCleanLocalPos(tSky, curSky); }
        CHECK(batch.DeferSetLocalPos(tSky, Vec3{static_cast<float>(i) * 0.25f, curSky.y, curSky.z}, elim));
    }

    // Before end-of-frame flush: ghostA flushed on read, while ghostB & sky stayed batched (0 native writes so far!)
    CHECK(nativeSetA == 133);
    CHECK(nativeGetWorldA == 133);
    CHECK(nativeSetB == 0);
    CHECK(nativeSetSky == 0);

    batch.Flush(
        applyNativeSet,
        [](void*, int32_t, float, void*) {},
        [](void*, int32_t, uint64_t, void*) {},
        [](void*, const Color4&, void*) {});

    // End-of-frame: ghostA was already clean (no duplicate flush), ghostB & sky flushed exactly once with packet 133 values
    CHECK(nativeSetA == 133);
    CHECK(nativeSetB == 1);
    CHECK(nativeSetSky == 1);
    CHECK(nativeLocalA.BitEquals(Vec3{133.0f, 1.0f, 2.0f}));
    CHECK(nativeLocalB.BitEquals(Vec3{133.0f * 2.0f + 10.0f + 0.5f, 1.0f, 2.0f}));
    CHECK(nativeLocalSky.BitEquals(Vec3{133.0f * 0.25f, 3.0f, 4.0f}));

    // Stationary replay frame: repeated writes of identical localPosition keep worldPos cached!
    nativeSetA = 0; nativeGetWorldA = 0;
    batch.CacheCleanLocalPos(tGhostA, nativeLocalA);
    Vec3 wCheck{};
    CHECK(!batch.TryGetWorldPos(tGhostA, wCheck));
    batch.CacheCleanWorldPos(tGhostA, toWorldA());
    for (int i = 0; i < 10; ++i) {
        CHECK(batch.DeferSetLocalPos(tGhostA, nativeLocalA, elim));
        CHECK(elim == true);
        CHECK(batch.TryGetWorldPos(tGhostA, wCheck));
        CHECK(wCheck.BitEquals(toWorldA()));
    }
    CHECK(nativeSetA == 0 && nativeGetWorldA == 0);

    // Mutating ANY other transform invalidates cached worldPos (defensive against parent-child hierarchies)
    CHECK(batch.DeferSetLocalPos(tSky, Vec3{99.0f, 3.0f, 4.0f}, elim));
    CHECK(!batch.TryGetWorldPos(tGhostA, wCheck));
}

void TestMaterialColorCoalesceAndOverflow() {
    VisualBatch batch;
    void* matA = reinterpret_cast<void*>(0x5001);
    void* matB = reinterpret_cast<void*>(0x5002);

    bool elim = false;
    int elimCount = 0;
    for (int i = 0; i < 40; ++i) {
        Color4 cA{static_cast<float>(i) * 0.01f, 0.5f, 0.25f, 1.0f};
        Color4 cB{1.0f, static_cast<float>(i) * 0.02f, 0.0f, 0.75f};
        CHECK(batch.DeferSetMatColor(matA, cA, elim));
        if (elim) ++elimCount;
        CHECK(batch.DeferSetMatColor(matB, cB, elim));
        if (elim) ++elimCount;
    }
    CHECK(elimCount == 39 * 2);

    struct CRec { void* m; Color4 c; };
    std::vector<CRec> cOut;
    batch.Flush(
        [](void*, const Vec3&, void*) {},
        [](void*, int32_t, float, void*) {},
        [](void*, int32_t, uint64_t, void*) {},
        [&](void* m, const Color4& c, void*) { cOut.push_back({m, c}); });

    CHECK(batch.Empty());
    CHECK(cOut.size() == 2);
    CHECK(cOut[0].m == matA && cOut[0].c.BitEquals(Color4{0.39f, 0.5f, 0.25f, 1.0f}));
    CHECK(cOut[1].m == matB && cOut[1].c.BitEquals(Color4{1.0f, 0.78f, 0.0f, 0.75f}));

    // Overflow beyond kMaxMatColorEntries returns false cleanly
    for (size_t i = 0; i < VisualBatch::kMaxMatColorEntries; ++i) {
        void* m = reinterpret_cast<void*>(0x6000 + i * 8);
        CHECK(batch.DeferSetMatColor(m, Color4{1, 0, 0, 1}, elim));
        CHECK(!elim);
    }
    CHECK(!batch.DeferSetMatColor(reinterpret_cast<void*>(0x9999), Color4{0, 1, 0, 1}, elim));
    CHECK(!elim);
}

} // namespace

int main() {
    TestTransformCoalesceAndReadBack();
    TestMaterialFloatAndTexOffsetCoalesce();
    TestOverflowFallsThroughCleanly();
    TestSetGhostCursorPosReadAfterWriteCoherency();
    TestMaterialColorCoalesceAndOverflow();
    std::printf("ALL 5 visual_batch unit tests PASSED\n");
    return 0;
}
