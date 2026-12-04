#pragma once
#include "steam_achievement_diagnostics.h"
#include <cstdint>
#include <cstddef>
#include <cstring>

namespace bo2lan::achievements::callbacks {
// Historical Win32 Steamworks payload layouts, verified against the 011-era
// UserStatsCommon.h declarations. No Steam ID or achievement name is logged.
constexpr int kReceived = 1101;
constexpr int kStored = 1102;
constexpr int kAchievement = 1103;
#pragma pack(push, 8)
struct Received {
    std::uint64_t game;
    std::int32_t result;
    std::uint64_t user;
};
struct Stored {
    std::uint64_t game;
    std::int32_t result;
};
struct Achievement {
    std::uint64_t game;
    bool group;
    char name[128];
    std::uint32_t current;
    std::uint32_t maximum;
};
#pragma pack(pop)
static_assert(sizeof(Received) == 24 && offsetof(Received, user) == 16);
static_assert(sizeof(Stored) == 16);
static_assert(sizeof(Achievement) == 152 && offsetof(Achievement, current) == 140 &&
              offsetof(Achievement, maximum) == 144);
enum class Kind { Ignored, StatsReceived, StatsStored, AchievementProgress, AchievementStored };
struct Event {
    Kind kind = Kind::Ignored;
    std::int32_t result = 0;
    std::uint32_t current = 0;
    std::uint32_t maximum = 0;
};
inline Event Decode(int id, const void* payload, std::size_t size) noexcept {
    if (!payload) return {};
    if (id == kReceived && size == sizeof(Received)) {
        Received data{};
        std::memcpy(&data, payload, sizeof(data));
        if (data.game != kZombiesAppId) return {};
        return {Kind::StatsReceived, data.result};
    }
    if (id == kStored && size == sizeof(Stored)) {
        Stored data{};
        std::memcpy(&data, payload, sizeof(data));
        if (data.game != kZombiesAppId) return {};
        return {Kind::StatsStored, data.result};
    }
    if (id == kAchievement && size == sizeof(Achievement)) {
        Achievement data{};
        std::memcpy(&data, payload, sizeof(data));
        if (data.game != kZombiesAppId) return {};
        return {data.current == 0 && data.maximum == 0 ? Kind::AchievementStored :
            Kind::AchievementProgress, 0, data.current, data.maximum};
    }
    return {};
}
} // namespace bo2lan::achievements::callbacks
