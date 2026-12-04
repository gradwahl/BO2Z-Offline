#include "steam_achievement_diagnostics.h"
#include "steam_achievement_legacy.h"
#include "steam_achievement_observer.h"
#include <iostream>
#include <cstring>
using namespace bo2lan::achievements;
#define CHECK(x) do { if (!(x)) { std::cerr << "Failed: " #x << '\n'; return 1; } } while (0)
struct Fake { std::uint32_t total = 3; unsigned calls = 0; bool ready = true; bool partial = false; };
static std::uint32_t Count(void* p) { return static_cast<Fake*>(p)->total; }
static const char* Name(void*, std::uint32_t i) {
    static const char* names[] = {"ONE", "TWO", "THREE"};
    return i < 3 ? names[i] : nullptr;
}
static bool Get(void* p, const char* name, bool* earned) {
    auto& f = *static_cast<Fake*>(p);
    ++f.calls;
    *earned = std::strcmp(name, "ONE") == 0;
    return f.ready && !(f.partial && std::strcmp(name, "TWO") == 0);
}
#if defined(_MSC_VER) && defined(_M_IX86)
// Independent mock vtables exercise the same calling conventions and slot
// selection as the Win32 adapter, without loading Steam or changing stats.
struct FakeUtils {
    std::uint32_t app = kZombiesAppId;
    virtual void U0() {} virtual void U1() {} virtual void U2() {}
    virtual void U3() {} virtual void U4() {} virtual void U5() {}
    virtual void U6() {} virtual void U7() {} virtual void U8() {}
    virtual std::uint32_t App() { return app; }
};
struct FakeLegacyStats {
    Fake f;
    virtual void S0() {} virtual void S1() {} virtual void S2() {}
    virtual void S3() {} virtual void S4() {} virtual void S5() {}
    virtual bool Read(const char* name, bool* earned) { return Get(&f, name, earned); }
    virtual void S7() {} virtual void S8() {} virtual void S9() {}
    virtual void S10() {} virtual void S11() {} virtual void S12() {} virtual void S13() {}
    virtual std::uint32_t Total() { return Count(&f); }
    virtual const char* At(std::uint32_t i) { return Name(&f, i); }
};
#endif

// In-process test sink only: no Steam DLL, no real callback registration,
// no game process and no achievement/stat mutations.
namespace {
struct Captured {
    unsigned calls = 0;
    int id = 0;
    callbacks::Event event{};
    bool failed = false;
};
Captured captured;
void Capture(int id, const callbacks::Event& event, bool failed) {
    ++captured.calls;
    captured.id = id;
    captured.event = event;
    captured.failed = failed;
}
class FakeDispatcher {
    callbacks::CallbackBase* callback_;
public:
    explicit FakeDispatcher(callbacks::CallbackBase& observer) : callback_(&observer) {}
    bool Deliver(void* payload, std::size_t size) {
        if (size != static_cast<std::size_t>(callback_->GetCallbackSizeBytes())) return false;
        callback_->Run(payload);
        return true;
    }
    void DeliverResult(void* payload, bool failed) { callback_->Run(payload, failed, 42); }
};
}

int main() {
    using namespace callbacks;
    Received received{kZombiesAppId, 1, 123};
    CHECK(Decode(kReceived, &received, sizeof(received)).kind == Kind::StatsReceived);
    CHECK(Decode(kReceived, &received, sizeof(received)).result == 1);
    received.game = 202970;
    CHECK(Decode(kReceived, &received, sizeof(received)).kind == Kind::Ignored);
    Stored stored{kZombiesAppId, 8};
    CHECK(Decode(kStored, &stored, sizeof(stored)).kind == Kind::StatsStored);
    CHECK(Decode(kStored, &stored, sizeof(stored)).result == 8);
    CHECK(Decode(kStored, &stored, sizeof(stored)-1).kind == Kind::Ignored);
    CHECK(Decode(kStored, nullptr, sizeof(stored)).kind == Kind::Ignored);
    Achievement achievement{};
    achievement.game = kZombiesAppId;
    CHECK(Decode(kAchievement, &achievement, sizeof(achievement)).kind == Kind::AchievementStored);
    achievement.current = 1; achievement.maximum = 3;
    auto progress = Decode(kAchievement, &achievement, sizeof(achievement));
    CHECK(progress.kind == Kind::AchievementProgress && progress.current == 1 && progress.maximum == 3);
    achievement.game = 202970;
    CHECK(Decode(kAchievement, &achievement, sizeof(achievement)).kind == Kind::Ignored);

    // Exercise the actual observer class via its callback base, using only
    // local fixtures. This is NOT a live Steam callback delivery test.
    Observer<kReceived, Received, Capture> receivedObserver;
    Observer<kStored, Stored, Capture> storedObserver;
    Observer<kAchievement, Achievement, Capture> achievementObserver;
    FakeDispatcher receiveDispatch(receivedObserver);
    FakeDispatcher storeDispatch(storedObserver);
    FakeDispatcher achievementDispatch(achievementObserver);
    captured = {};
    received.game = kZombiesAppId;
    CHECK(receiveDispatch.Deliver(&received, sizeof(received)));
    CHECK(captured.calls == 1 && captured.id == kReceived &&
          captured.event.kind == Kind::StatsReceived && captured.event.result == 1 && !captured.failed);
    received.game = 202970;
    CHECK(receiveDispatch.Deliver(&received, sizeof(received)));
    CHECK(captured.calls == 1);
    CHECK(receiveDispatch.Deliver(nullptr, sizeof(received)));
    CHECK(captured.calls == 1);
    CHECK(!storeDispatch.Deliver(&stored, sizeof(stored)-1));
    CHECK(captured.calls == 1);
    CHECK(storeDispatch.Deliver(&stored, sizeof(stored)));
    CHECK(captured.calls == 2 && captured.id == kStored &&
          captured.event.kind == Kind::StatsStored && captured.event.result == 8 && !captured.failed);
    stored.result = 1;
    storeDispatch.DeliverResult(&stored, false);
    CHECK(captured.calls == 3 && captured.event.result == 1 && !captured.failed);
    storeDispatch.DeliverResult(nullptr, true);
    CHECK(captured.calls == 4 && captured.id == kStored && captured.failed &&
          captured.event.kind == Kind::Ignored);
    achievement.game = kZombiesAppId;
    CHECK(achievementDispatch.Deliver(&achievement, sizeof(achievement)));
    CHECK(captured.calls == 5 && captured.id == kAchievement && !captured.failed &&
          captured.event.kind == Kind::AchievementProgress &&
          captured.event.current == 1 && captured.event.maximum == 3);
    achievement.current = 0; achievement.maximum = 0;
    CHECK(achievementDispatch.Deliver(&achievement, sizeof(achievement)));
    CHECK(captured.calls == 6 && captured.event.kind == Kind::AchievementStored);
    achievement.game = 202970;
    CHECK(achievementDispatch.Deliver(&achievement, sizeof(achievement)));
    CHECK(captured.calls == 6);
    std::cout << "Mock callback delivery checks passed (no Steam connection used).\n";
    Fake f;
    ReadApi api{&f, Count, Name, Get};
    CHECK(ReadSnapshot(202970, api).state == State::WrongApp);
    CHECK(f.calls == 0);
    CHECK(ReadSnapshot(kZombiesAppId, {}).state == State::Unavailable);
    CHECK(f.calls == 0);
    f.total = 0;
    CHECK(ReadSnapshot(kZombiesAppId, api).state == State::Pending);
    f.total = kMaxAchievements + 1;
    CHECK(ReadSnapshot(kZombiesAppId, api).state == State::InvalidSchema);
    CHECK(f.calls == 0);
    f.total = 3; f.ready = false;
    const auto pending = ReadSnapshot(kZombiesAppId, api);
    CHECK(pending.state == State::Pending && pending.readable == 0 && pending.unlocked == 0);
    f.ready = true; f.partial = true;
    const auto partial = ReadSnapshot(kZombiesAppId, api);
    CHECK(partial.state == State::Partial && partial.total == 3 && partial.readable == 2 && partial.unlocked == 1);
    f.partial = false;
    const auto ready = ReadSnapshot(kZombiesAppId, api);
    CHECK(ready.state == State::Ready && ready.total == 3 && ready.readable == 3 && ready.unlocked == 1);
    CHECK(ready == ReadSnapshot(kZombiesAppId, api));
    CHECK(ready != partial);
    f.total = 4;
    CHECK(ReadSnapshot(kZombiesAppId, api).state == State::Partial);
#if defined(_MSC_VER) && defined(_M_IX86)
    FakeUtils utils;
    FakeLegacyStats stats;
    CHECK(legacy::Read(nullptr, &stats).state == State::Pending);
    utils.app = 202970;
    CHECK(legacy::Read(&utils, &stats).state == State::WrongApp);
    CHECK(stats.f.calls == 0);
    utils.app = kZombiesAppId;
    CHECK(legacy::Read(&utils, nullptr).state == State::Pending);
    const auto legacyReady = legacy::Read(&utils, &stats);
    CHECK(legacyReady.interface == Interface::Legacy011);
    CHECK(legacyReady.state == State::Ready && legacyReady.total == 3 &&
          legacyReady.readable == 3 && legacyReady.unlocked == 1);
    CHECK(stats.f.calls == 3);
    stats.f.ready = false;
    CHECK(legacy::Read(&utils, &stats).state == State::Pending);
#endif
    return 0;
}
