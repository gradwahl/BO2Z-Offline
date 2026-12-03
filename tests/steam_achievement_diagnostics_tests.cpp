#include "steam_achievement_diagnostics.h"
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
int main() {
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
    return 0;
}
