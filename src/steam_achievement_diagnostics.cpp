#include "steam_achievement_diagnostics.h"
#include <windows.h>

namespace bo2lan::achievements {
namespace {
struct ModuleReference {
    HMODULE module = nullptr;
    ~ModuleReference() { if (module) FreeLibrary(module); }
};
template<class T> T Export(HMODULE module, const char* name) noexcept {
    return reinterpret_cast<T>(GetProcAddress(module, name));
}
using Accessor = void* (__cdecl*)();
using AppId = std::uint32_t (__cdecl*)(void*);
using ReleaseThread = void (__cdecl*)();
struct ThreadMemory {
    ReleaseThread release;
    ~ThreadMemory() { release(); }
};
}

Snapshot ReadNativeSnapshot() noexcept {
    ModuleReference steam;
    // Acquire a reference to the already loaded retail library, never load
    // another copy and never assume a legacy interface's vtable layout.
    if (!GetModuleHandleExW(0, L"steam_api.dll", &steam.module)) return {};
    const auto utils = Export<Accessor>(steam.module, "SteamAPI_SteamUtils_v010");
    const auto app = Export<AppId>(steam.module, "SteamAPI_ISteamUtils_GetAppID");
    const auto stats = Export<Accessor>(steam.module, "SteamAPI_SteamUserStats_v012");
    const auto release = Export<ReleaseThread>(steam.module, "SteamAPI_ReleaseCurrentThreadMemory");
    ReadApi api;
    api.count = Export<decltype(api.count)>(steam.module, "SteamAPI_ISteamUserStats_GetNumAchievements");
    api.name = Export<decltype(api.name)>(steam.module, "SteamAPI_ISteamUserStats_GetAchievementName");
    api.get = Export<decltype(api.get)>(steam.module, "SteamAPI_ISteamUserStats_GetAchievement");
    if (!utils || !app || !stats || !release || !api.count || !api.name || !api.get)
        return {};
    ThreadMemory memory{release};
    auto* u = utils();
    if (!u) return {State::Pending};
    const auto id = app(u);
    if (id != kZombiesAppId) return {State::WrongApp};
    api.context = stats();
    if (!api.context) return {State::Pending};
    return ReadSnapshot(id, api);
}
} // namespace bo2lan::achievements
