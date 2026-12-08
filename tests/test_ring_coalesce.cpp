#include "ring_coalesce.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using mousefix::CoalesceRingBufferMouseMoves;
using mousefix::InputEventLayout;

namespace {

constexpr int32_t kStdMouseMoveType = 6;
constexpr int32_t kEventTypeMouseClick = 2;
constexpr int32_t kEventTypeKey = 0;

void Expect(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
        std::exit(1);
    }
}

#define CHECK(expr) Expect((expr), #expr, __LINE__)

bool Near(double a, double b, double eps = 1e-5) {
    return std::fabs(a - b) <= eps;
}

struct TestEvent48 {
    void* targetDevice;
    double stopwatchTime;
    int32_t eventType;
    uint32_t pad14;
    float posX;
    float posY;
    float deltaX;
    float deltaY;
    uint8_t isReplayed;
    uint8_t pad29[7];
};

InputEventLayout MakeStdLayout() {
    InputEventLayout l{};
    l.stride = sizeof(TestEvent48);
    l.offTargetDevice = static_cast<int32_t>(offsetof(TestEvent48, targetDevice));
    l.offStopwatchTime = static_cast<int32_t>(offsetof(TestEvent48, stopwatchTime));
    l.offEventType = static_cast<int32_t>(offsetof(TestEvent48, eventType));
    l.offPosX = static_cast<int32_t>(offsetof(TestEvent48, posX));
    l.offPosY = static_cast<int32_t>(offsetof(TestEvent48, posY));
    l.offDeltaX = static_cast<int32_t>(offsetof(TestEvent48, deltaX));
    l.offDeltaY = static_cast<int32_t>(offsetof(TestEvent48, deltaY));
    l.offIsReplayed = static_cast<int32_t>(offsetof(TestEvent48, isReplayed));
    l.mousePositionType = kStdMouseMoveType;
    return l;
}

TestEvent48 MakeMove(void* dev, double t, float x, float y, float dx, float dy, uint8_t replayed = 0) {
    TestEvent48 e{};
    e.targetDevice = dev;
    e.stopwatchTime = t;
    e.eventType = kStdMouseMoveType;
    e.posX = x;
    e.posY = y;
    e.deltaX = dx;
    e.deltaY = dy;
    e.isReplayed = replayed;
    return e;
}

TestEvent48 MakeOther(void* dev, double t, int32_t type, float x = 0.0f, float y = 0.0f) {
    TestEvent48 e{};
    e.targetDevice = dev;
    e.stopwatchTime = t;
    e.eventType = type;
    e.posX = x;
    e.posY = y;
    return e;
}

void TestMenuFullCoalesceContiguous() {
    const InputEventLayout layout = MakeStdLayout();
    void* dev = reinterpret_cast<void*>(0x1000);
    std::vector<TestEvent48> buf(16);
    int32_t r = 0, w = 0;
    auto push = [&](const TestEvent48& e) { buf[static_cast<size_t>(w)] = e; w = (w + 1) & 15; };

    push(MakeMove(dev, 1.000, 10, 20, 1, 2));
    push(MakeMove(dev, 1.005, 13, 25, 3, 5));
    push(MakeMove(dev, 1.010, 18, 21, 5, -4));
    push(MakeMove(dev, 1.015, 20, 22, 2, 1));

    const uint32_t merged = CoalesceRingBufferMouseMoves(
        reinterpret_cast<uint8_t*>(buf.data()), 16, r, w, layout, -1.0);
    CHECK(merged == 3);
    CHECK(w == 1);
    CHECK(buf[0].eventType == kStdMouseMoveType);
    CHECK(Near(buf[0].posX, 20.0));
    CHECK(Near(buf[0].posY, 22.0));
    CHECK(Near(buf[0].deltaX, 11.0));
    CHECK(Near(buf[0].deltaY, 4.0));
    CHECK(Near(buf[0].stopwatchTime, 1.015));
}

void TestInterleavedClicksAndKeys() {
    const InputEventLayout layout = MakeStdLayout();
    void* dev = reinterpret_cast<void*>(0x1000);
    std::vector<TestEvent48> buf(16);
    int32_t r = 2, w = 2;
    auto push = [&](const TestEvent48& e) { buf[static_cast<size_t>(w)] = e; w = (w + 1) & 15; };

    push(MakeMove(dev, 1.000, 10, 10, 2, 3));
    push(MakeMove(dev, 1.001, 15, 12, 5, 2));
    push(MakeOther(dev, 1.002, kEventTypeMouseClick, 15, 12));
    push(MakeMove(dev, 1.003, 20, 15, 5, 3));
    push(MakeMove(dev, 1.004, 21, 16, 1, 1));
    push(MakeOther(dev, 1.005, kEventTypeKey));
    push(MakeMove(dev, 1.006, 25, 20, 4, 4));

    const uint32_t merged = CoalesceRingBufferMouseMoves(
        reinterpret_cast<uint8_t*>(buf.data()), 16, r, w, layout, -1.0);
    CHECK(merged == 2);
    CHECK(((w - r) & 15) == 5);

    const TestEvent48& e0 = buf[(r + 0) & 15];
    const TestEvent48& e1 = buf[(r + 1) & 15];
    const TestEvent48& e2 = buf[(r + 2) & 15];
    const TestEvent48& e3 = buf[(r + 3) & 15];
    const TestEvent48& e4 = buf[(r + 4) & 15];

    CHECK(e0.eventType == kStdMouseMoveType && Near(e0.posX, 15.0) && Near(e0.deltaX, 7.0) && Near(e0.deltaY, 5.0));
    CHECK(e1.eventType == kEventTypeMouseClick && Near(e1.stopwatchTime, 1.002));
    CHECK(e2.eventType == kStdMouseMoveType && Near(e2.posX, 21.0) && Near(e2.deltaX, 6.0) && Near(e2.deltaY, 4.0));
    CHECK(e3.eventType == kEventTypeKey && Near(e3.stopwatchTime, 1.005));
    CHECK(e4.eventType == kStdMouseMoveType && Near(e4.deltaX, 4.0));
}

void TestWrapAroundRingBuffer() {
    const InputEventLayout layout = MakeStdLayout();
    void* dev = reinterpret_cast<void*>(0x2000);
    std::vector<TestEvent48> buf(8);
    int32_t r = 6, w = 6;
    auto push = [&](const TestEvent48& e) { buf[static_cast<size_t>(w)] = e; w = (w + 1) & 7; };

    push(MakeMove(dev, 2.000, 1, 1, 1, 0));
    push(MakeMove(dev, 2.001, 2, 2, 1, 1));
    push(MakeMove(dev, 2.002, 5, 4, 3, 2));
    push(MakeOther(dev, 2.003, kEventTypeMouseClick));
    push(MakeMove(dev, 2.004, 6, 5, 1, 1));
    push(MakeMove(dev, 2.005, 8, 9, 2, 4));

    CHECK(r == 6 && w == 4);

    const uint32_t merged = CoalesceRingBufferMouseMoves(
        reinterpret_cast<uint8_t*>(buf.data()), 8, r, w, layout, -1.0);
    CHECK(merged == 3);
    CHECK(w == 1);
    CHECK(buf[6].eventType == kStdMouseMoveType && Near(buf[6].posX, 5.0) && Near(buf[6].deltaX, 5.0));
    CHECK(buf[7].eventType == kEventTypeMouseClick && Near(buf[7].stopwatchTime, 2.003));
    CHECK(buf[0].eventType == kStdMouseMoveType && Near(buf[0].posX, 8.0) && Near(buf[0].deltaY, 5.0));
}

void TestGameplayHighPollingBucketCoalesce() {
    const InputEventLayout layout = MakeStdLayout();
    void* dev = reinterpret_cast<void*>(0x3000);
    std::vector<TestEvent48> buf(64);
    int32_t r = 50, w = 50;

    double totalDx = 0.0, totalDy = 0.0;
    for (int i = 0; i < 40; ++i) {
        const double t = 10.0 + i * 0.000125;
        totalDx += 0.5;
        totalDy += -0.25;
        buf[static_cast<size_t>(w)] = MakeMove(dev, t, static_cast<float>(i + 1), static_cast<float>(100 - i), 0.5f, -0.25f);
        w = (w + 1) & 63;
    }

    const uint32_t merged = CoalesceRingBufferMouseMoves(
        reinterpret_cast<uint8_t*>(buf.data()), 64, r, w, layout, 0.001);
    const uint32_t remaining = static_cast<uint32_t>((w - r) & 63);
    CHECK(remaining == 5);
    CHECK(merged == 35);

    double sumDx = 0.0, sumDy = 0.0;
    for (uint32_t i = 0; i < remaining; ++i) {
        const TestEvent48& e = buf[(static_cast<uint32_t>(r) + i) & 63];
        sumDx += e.deltaX;
        sumDy += e.deltaY;
    }
    CHECK(Near(sumDx, totalDx));
    CHECK(Near(sumDy, totalDy));
}

void TestReplayedAndDifferentDevicesNeverMerge() {
    const InputEventLayout layout = MakeStdLayout();
    void* devA = reinterpret_cast<void*>(0xA000);
    void* devB = reinterpret_cast<void*>(0xB000);
    std::vector<TestEvent48> buf(16);
    int32_t r = 0, w = 0;
    auto push = [&](const TestEvent48& e) { buf[static_cast<size_t>(w)] = e; w = (w + 1) & 15; };

    push(MakeMove(devA, 1.000, 1, 1, 1, 1, 0));
    push(MakeMove(devB, 1.0001, 2, 2, 2, 2, 0));
    push(MakeMove(devB, 1.0002, 3, 3, 3, 3, 1));
    push(MakeMove(devB, 1.0003, 4, 4, 4, 4, 0));

    CHECK(CoalesceRingBufferMouseMoves(reinterpret_cast<uint8_t*>(buf.data()), 16, r, w, layout, -1.0) == 0);
    CHECK(w == 4);
}

void TestDynamicShuffled64ByteLayoutAndCustomEnum() {
    // Proves zero dependence on 48-byte layout, field order, or MousePosition == 6.
    struct ShuffledEvent64 {
        uint8_t isReplayed;
        uint8_t reserved[3];
        int32_t eventType;
        uint64_t opaqueTag; // extra game field that must survive intact on non-merged copy
        float deltaY;
        float posY;
        float deltaX;
        float posX;
        double stopwatchTime;
        void* targetDevice;
        uint8_t tailPayload[16];
    };
    static_assert(sizeof(ShuffledEvent64) == 64, "Synthetic 64-byte shuffled layout");

    constexpr int32_t kCustomMoveEnum = 42;
    InputEventLayout layout{};
    layout.stride = sizeof(ShuffledEvent64);
    layout.offTargetDevice = static_cast<int32_t>(offsetof(ShuffledEvent64, targetDevice));
    layout.offStopwatchTime = static_cast<int32_t>(offsetof(ShuffledEvent64, stopwatchTime));
    layout.offEventType = static_cast<int32_t>(offsetof(ShuffledEvent64, eventType));
    layout.offPosX = static_cast<int32_t>(offsetof(ShuffledEvent64, posX));
    layout.offPosY = static_cast<int32_t>(offsetof(ShuffledEvent64, posY));
    layout.offDeltaX = static_cast<int32_t>(offsetof(ShuffledEvent64, deltaX));
    layout.offDeltaY = static_cast<int32_t>(offsetof(ShuffledEvent64, deltaY));
    layout.offIsReplayed = static_cast<int32_t>(offsetof(ShuffledEvent64, isReplayed));
    layout.mousePositionType = kCustomMoveEnum;
    CHECK(layout.IsValid());

    void* dev = reinterpret_cast<void*>(0xDEAD);
    std::vector<ShuffledEvent64> buf(8);
    int32_t r = 0, w = 0;
    auto push = [&](const ShuffledEvent64& e) { buf[static_cast<size_t>(w)] = e; w = (w + 1) & 7; };

    ShuffledEvent64 m1{};
    m1.eventType = kCustomMoveEnum; m1.targetDevice = dev; m1.stopwatchTime = 5.000;
    m1.posX = 10; m1.posY = 20; m1.deltaX = 3; m1.deltaY = 4;

    ShuffledEvent64 m2{};
    m2.eventType = kCustomMoveEnum; m2.targetDevice = dev; m2.stopwatchTime = 5.002;
    m2.posX = 15; m2.posY = 29; m2.deltaX = 5; m2.deltaY = 9;

    ShuffledEvent64 key{};
    key.eventType = 99; key.targetDevice = dev; key.stopwatchTime = 5.003;
    key.opaqueTag = 0x1122334455667788ULL;
    key.tailPayload[15] = 0xAB;

    push(m1);
    push(m2);
    push(key);

    const uint32_t merged = CoalesceRingBufferMouseMoves(
        reinterpret_cast<uint8_t*>(buf.data()), 8, r, w, layout, -1.0);
    CHECK(merged == 1);
    CHECK(w == 2);
    CHECK(Near(buf[0].posX, 15.0) && Near(buf[0].posY, 29.0));
    CHECK(Near(buf[0].deltaX, 8.0) && Near(buf[0].deltaY, 13.0));
    CHECK(Near(buf[0].stopwatchTime, 5.002));
    // Non-merged event copied with full stride intact
    CHECK(buf[1].eventType == 99);
    CHECK(buf[1].opaqueTag == 0x1122334455667788ULL);
    CHECK(buf[1].tailPayload[15] == 0xAB);
}

void TestDisabledInvalidLayoutAndEdgeCases() {
    const InputEventLayout layout = MakeStdLayout();
    void* dev = reinterpret_cast<void*>(0x1000);
    std::vector<TestEvent48> buf(8);
    buf[0] = MakeMove(dev, 1.0, 1, 1, 1, 1);
    buf[1] = MakeMove(dev, 1.0001, 2, 2, 2, 2);

    int32_t w = 2;
    CHECK(CoalesceRingBufferMouseMoves(reinterpret_cast<uint8_t*>(buf.data()), 8, 0, w, layout, 0.0) == 0);
    CHECK(w == 2);

    // Invalid layout safely rejected
    InputEventLayout bad = layout;
    bad.offDeltaY = 100; // out of bounds
    CHECK(!bad.IsValid());
    CHECK(CoalesceRingBufferMouseMoves(reinterpret_cast<uint8_t*>(buf.data()), 8, 0, w, bad, -1.0) == 0);

    // Non power-of-2 capacity safely rejected
    CHECK(CoalesceRingBufferMouseMoves(reinterpret_cast<uint8_t*>(buf.data()), 6, 0, w, layout, -1.0) == 0);
}

} // namespace

int main() {
    TestMenuFullCoalesceContiguous();
    TestInterleavedClicksAndKeys();
    TestWrapAroundRingBuffer();
    TestGameplayHighPollingBucketCoalesce();
    TestReplayedAndDifferentDevicesNeverMerge();
    TestDynamicShuffled64ByteLayoutAndCustomEnum();
    TestDisabledInvalidLayoutAndEdgeCases();
    std::printf("ALL 7 ring_coalesce unit tests PASSED\n");
    return 0;
}
