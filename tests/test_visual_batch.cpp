#include "visual_batch.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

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
        [](void*, int32_t, uint64_t, void*) {});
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
        [](void*, int32_t, uint64_t, void*) {});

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
        [&](void* m, int32_t id, uint64_t v, void*) { tOut.push_back({m, id, v}); });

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
}

} // namespace

int main() {
    TestTransformCoalesceAndReadBack();
    TestMaterialFloatAndTexOffsetCoalesce();
    TestOverflowFallsThroughCleanly();
    std::printf("ALL 3 visual_batch unit tests PASSED\n");
    return 0;
}
