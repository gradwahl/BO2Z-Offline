#include "steam_achievement_diagnostics.h"
#include "steam_achievement_legacy.h"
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

// Refuse unknown legacy DLLs. These metadata and export RVAs are from the
// actual 2012 BO2 retail DLL's dumpbin report; the matching version strings
// were independently observed in that same file. This is an ABI guard,
// not a cryptographic authenticity check.
bool IsKnownLegacy(HMODULE module) noexcept {
    const auto* base = reinterpret_cast<const unsigned char*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE ||
        dos->e_lfanew < sizeof(IMAGE_DOS_HEADER) || dos->e_lfanew > 4096) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt->FileHeader.TimeDateStamp != 0x503D489B ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) return false;
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir.VirtualAddress || dir.Size < sizeof(IMAGE_EXPORT_DIRECTORY) ||
        dir.VirtualAddress >= nt->OptionalHeader.SizeOfImage ||
        dir.Size > nt->OptionalHeader.SizeOfImage - dir.VirtualAddress) return false;
    const auto* exports = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + dir.VirtualAddress);
    return exports->NumberOfFunctions == 56 && exports->NumberOfNames == 56 &&
        reinterpret_cast<const unsigned char*>(GetProcAddress(module, "SteamUserStats")) == base + 0x2BF0 &&
        reinterpret_cast<const unsigned char*>(GetProcAddress(module, "SteamUtils")) == base + 0x2BC0;
}

Snapshot ReadLegacy(HMODULE module) noexcept {
#if defined(_MSC_VER) && defined(_M_IX86)
    if (!IsKnownLegacy(module)) return {};
    const auto utils = Export<Accessor>(module, "SteamUtils");
    const auto stats = Export<Accessor>(module, "SteamUserStats");
    if (!utils || !stats) return {};
    auto* u = utils();
    // Check the app context before obtaining or querying user stats.
    if (!u || legacy::App(u) != kZombiesAppId) return legacy::Read(u, nullptr);
    return legacy::Read(u, stats());
#else
    return {};
#endif
}
}

Snapshot ReadNativeSnapshot() noexcept {
    ModuleReference steam;
    // Acquire a reference to the already loaded retail library, never load
    // another copy. The legacy adapter is restricted to a known retail ABI.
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
        return ReadLegacy(steam.module);
    ThreadMemory memory{release};
    auto* u = utils();
    if (!u) return {State::Pending};
    const auto id = app(u);
    if (id != kZombiesAppId) return {State::WrongApp};
    api.context = stats();
    if (!api.context) return {State::Pending};
    auto result = ReadSnapshot(id, api);
    result.interface = Interface::ModernFlat;
    return result;
}
} // namespace bo2lan::achievements
