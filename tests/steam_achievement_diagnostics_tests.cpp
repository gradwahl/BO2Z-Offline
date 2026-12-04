#include "steam_achievement_diagnostics.h"
#include "steam_achievement_legacy.h"
#include "steam_achievement_callbacks.h"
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
