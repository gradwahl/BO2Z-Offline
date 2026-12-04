#include "steam_achievement_diagnostics.h"
#include "steam_achievement_legacy.h"
#include "steam_achievement_callbacks.h"
#include "log.h"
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

#if defined(_MSC_VER) && defined(_M_IX86)
// Exact CCallbackBase ABI for this retail Steam library. Do not add a virtual
// destructor: Steam invokes these three slots. No callback pump is installed.
class CallbackBase {
public:
    virtual void Run(void*) = 0;
    virtual void Run(void*, bool, std::uint64_t) = 0;
    virtual int GetCallbackSizeBytes() = 0;
protected:
    std::uint8_t flags_ = 0;
    int callback_ = 0;
};
static_assert(sizeof(CallbackBase) == 12);
template<int Id, class Payload>
class Observer final : public CallbackBase {
public:
    void Run(void* p) override {
        const auto e = callbacks::Decode(Id, p, sizeof(Payload));
        switch (e.kind) {
        case callbacks::Kind::StatsReceived:
            Log("steam-award-observer: UserStatsReceived result=%d", e.result); break;
        case callbacks::Kind::StatsStored:
            Log("steam-award-observer: UserStatsStored result=%d", e.result); break;
        case callbacks::Kind::AchievementStored:
            Log("steam-award-observer: UserAchievementStored zero-progress notification (not proof of server sync)"); break;
        case callbacks::Kind::AchievementProgress:
            Log("steam-award-observer: UserAchievementStored progress=%u/%u", e.current, e.maximum); break;
        default: break;
        }
    }
    void Run(void* p, bool failed, std::uint64_t) override {
        if (failed) {
            Log("steam-award-observer: callback=%d IO failure", Id);
            return;
        }
        Run(p);
    }
    int GetCallbackSizeBytes() override { return sizeof(Payload); }
};
// Static, trivially destructible observers: the existing module and its
// diagnostics worker live for the duration of the process. The module is
// pinned before registration to avoid dangling callbacks if unloaded.
Observer<callbacks::kReceived, callbacks::Received> g_received;
Observer<callbacks::kStored, callbacks::Stored> g_stored;
Observer<callbacks::kAchievement, callbacks::Achievement> g_achievement;
#endif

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

bool RegisterNativeAwardObserver() noexcept {
#if defined(_MSC_VER) && defined(_M_IX86)
    ModuleReference steam;
    if (!GetModuleHandleExW(0, L"steam_api.dll", &steam.module) ||
        !IsKnownLegacy(steam.module)) return false;
    const auto utils = Export<Accessor>(steam.module, "SteamUtils");
    if (!utils) return false;
    auto* u = utils();
    if (!u || legacy::App(u) != kZombiesAppId) return false;
    using Register = void (__cdecl*)(CallbackBase*, int);
    const auto reg = Export<Register>(steam.module, "SteamAPI_RegisterCallback");
    if (!reg) return false;
    HMODULE self{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&g_received),
        &self)) return false;
    // Called once by the opt-in diagnostics worker after a readable snapshot.
    // Steam owns callback dispatch; no additional calls to RunCallbacks.
    reg(&g_received, callbacks::kReceived);
    reg(&g_stored, callbacks::kStored);
    reg(&g_achievement, callbacks::kAchievement);
    return true;
#else
    return false;
#endif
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
