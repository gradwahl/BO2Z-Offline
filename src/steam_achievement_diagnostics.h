#pragma once
// Read-only Steam achievement compatibility diagnostics, added by this fork.
#include <cstdint>

namespace bo2lan::achievements {
constexpr std::uint32_t kZombiesAppId = 212910;
constexpr std::uint32_t kMaxAchievements = 1024;

enum class State { Unavailable, WrongApp, Pending, InvalidSchema, Partial, Ready };
enum class Interface { Unknown, ModernFlat, Legacy011 };
inline const char* InterfaceName(Interface value) noexcept {
    switch (value) {
    case Interface::ModernFlat: return "modern-flat";
    case Interface::Legacy011: return "legacy-011/005";
    default: return "unknown";
    }
}

struct Snapshot {
    State state = State::Unavailable;
    std::uint32_t total = 0;
    std::uint32_t readable = 0;
    std::uint32_t unlocked = 0;
    Interface interface = Interface::Unknown;
    bool operator==(const Snapshot& b) const noexcept {
        return state == b.state && total == b.total &&
            readable == b.readable && unlocked == b.unlocked && interface == b.interface;
    }
    bool operator!=(const Snapshot& b) const noexcept { return !(*this == b); }
};

// The caller must use a verified, matching Steamworks interface and the
// game's initialized app context. No stats requests or writes are performed.
struct ReadApi {
    void* context = nullptr;
    std::uint32_t (*count)(void*) = nullptr;
    const char* (*name)(void*, std::uint32_t) = nullptr;
    bool (*get)(void*, const char*, bool*) = nullptr;
};

inline Snapshot ReadSnapshot(std::uint32_t appId, const ReadApi& api) noexcept {
    if (appId != kZombiesAppId) return {State::WrongApp};
    if (!api.context || !api.count || !api.name || !api.get) return {};
    const auto total = api.count(api.context);
    if (!total) return {State::Pending};
    if (total > kMaxAchievements) return {State::InvalidSchema};
    Snapshot result{State::Partial, total};
    for (std::uint32_t i = 0; i < total; ++i) {
        const auto* name = api.name(api.context, i);
        if (!name || !*name) continue;
        bool earned = false;
        if (!api.get(api.context, name, &earned)) continue;
        ++result.readable;
        if (earned) ++result.unlocked;
    }
    if (result.readable == total) result.state = State::Ready;
    else if (!result.readable) result.state = State::Pending;
    return result;
}

inline const char* StateName(State state) noexcept {
    switch (state) {
    case State::Unavailable: return "unsupported Steamworks exports";
    case State::WrongApp: return "wrong Steam app context";
    case State::Pending: return "achievement cache not ready";
    case State::InvalidSchema: return "unexpected achievement schema";
    case State::Partial: return "partial achievement cache";
    case State::Ready: return "achievement cache readable";
    }
    return "unknown";
}

// Queries only the original loaded DLL. Never initializes Steam, swaps DLLs,
// changes a Steam ID or App ID, or awards/stores achievements.
Snapshot ReadNativeSnapshot() noexcept;
// Register passive process-lifetime notifications, once after Steam init.
// No write, request, retry, hook, or callback pump is installed.
bool RegisterNativeAwardObserver() noexcept;
} // namespace bo2lan::achievements
