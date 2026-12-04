#pragma once
// Win32 MSVC ABI for the exact legacy Steam interface versions verified in BO2.
// Method ordinals cross-checked against ISteamUserStats011 and ISteamUtils005
// in SteamRE/open-steamworks. No mutation methods are exposed by this adapter.
#include "steam_achievement_diagnostics.h"

namespace bo2lan::achievements::legacy {
#if defined(_MSC_VER) && defined(_M_IX86)
template<class T> T Method(void* object, unsigned slot) noexcept {
    return reinterpret_cast<T>((*reinterpret_cast<void***>(object))[slot]);
}
inline std::uint32_t App(void* p) noexcept {
    using Fn = std::uint32_t (__thiscall*)(void*);
    return Method<Fn>(p, 9)(p);
}
inline std::uint32_t Count(void* p) noexcept {
    using Fn = std::uint32_t (__thiscall*)(void*);
    return Method<Fn>(p, 14)(p);
}
inline const char* Name(void* p, std::uint32_t i) noexcept {
    using Fn = const char* (__thiscall*)(void*, std::uint32_t);
    return Method<Fn>(p, 15)(p, i);
}
inline bool Get(void* p, const char* name, bool* earned) noexcept {
    using Fn = bool (__thiscall*)(void*, const char*, bool*);
    return Method<Fn>(p, 6)(p, name, earned);
}
inline Snapshot Read(void* utils, void* stats) noexcept {
    Snapshot result{State::Pending};
    result.interface = Interface::Legacy011;
    if (!utils) return result;
    const auto app = App(utils);
    if (app != kZombiesAppId) {
        result.state = State::WrongApp;
        return result;
    }
    if (!stats) return result;
    result = ReadSnapshot(app, {stats, Count, Name, Get});
    result.interface = Interface::Legacy011;
    return result;
}
#endif
} // namespace bo2lan::achievements::legacy
