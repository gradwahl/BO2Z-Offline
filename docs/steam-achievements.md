# Steam achievement integration — draft implementation

This fork preserves the original game's Steam API and native achievement rules.
This first stage adds **opt-in, read-only compatibility diagnostics**, not an
achievement unlocker. Native BO2 achievement generation and Steam's normal
storage/synchronization remain responsible for awards. No VAC, ownership,
authentication, executable fingerprint or networking checks are changed by
this patch. Public matchmaking remains out of scope.

## Enable and verify

1. Build the Win32 release from this branch and run the existing CTest suite.
2. Create an empty file called `steam-achievement-diagnostics.enabled` in
   `BO2Z-Offline/data/` next to the publisher resources. Remove the file to
   disable diagnostics on the next launch.
3. Launch through the existing launcher, with a legitimately owned copy.
   Confirm the local backend starts and the solo lobby is available.
4. Review `BO2Z-Offline/BO2Z-Offline.log`. Every five seconds the diagnostic
   may sample the already initialized Steam context; it logs only when
   state or counts change. It does not record Steam IDs or achievement names.
5. Record the initial Steam profile achievement count, complete a previously
   locked solo achievement through normal gameplay, end the match normally,
   exit, and reconnect Steam if it was offline. Compare the Steam profile
   with the initial count. A readable cache or local count change alone is
   not proof of a server-side unlock.
6. Repeat for Steam online/offline mode where the game allows it. Stop if
   Steam or the game rejects the session; do not override the rejection.

## Status interpretation

- **Unsupported Steamworks exports:** neither the modern flat exports nor the
  guarded legacy adapter matched. This does not imply the native game cannot
  award achievements. Do not replace the DLL or guess its ABI.
- **interface=legacy-011/005:** the read-only adapter for the observed retail
  2012 Steam DLL was selected. Its guard checks PE timestamp, architecture,
  export counts and accessor RVAs. These are ABI indicators, not a file hash.
- **Wrong Steam app context:** not Zombies (Steam App ID 212910); no query.
- **Achievement cache not ready / partial:** the game has not made all
  achievement states readable; a failed query is never interpreted as locked.
- **Achievement cache readable:** count and locally observed unlocked state
  are readable, but native award and server-side synchronization are untested.

## Remaining work before claiming support

- Initial live test of the legacy adapter read 50/50 states with 0 unlocked.
  A subsequent solo challenge test did not change the cache, and the Steam
  client log reported no upload needed at game exit. This does not prove
  which award-stage decision prevented the unlock.
- Run a controlled live gameplay test and confirm native achievement state
  changes and Steam synchronization. If the native game does not award
  achievements in solo offline mode, investigate the game's normal award
  conditions before designing any supported integration.
- Validate no regressions in normal launch, profile isolation and shutdown.
- Obtain maintainer review before shipping. This draft has no proof that
  Steam achievements unlock, nor any claim of compatibility with banned
  accounts.

References: [Steamworks ISteamUserStats](https://partner.steamgames.com/doc/api/ISteamUserStats)
and [Valve's versioned flat API declarations](https://github.com/ValveSoftware/source-sdk-2013/blob/master/src/public/steam/steam_api_flat.h).

Historical interface layouts: [ISteamUserStats011](https://github.com/SteamRE/open-steamworks/blob/master/Open%20Steamworks/ISteamUserStats011.h) and [ISteamUtils005](https://github.com/SteamRE/open-steamworks/blob/master/Open%20Steamworks/ISteamUtils005.h). The adapter contains only read-only method calls, not the full headers.

## Optional native notification observer (experimental)

Keep the original diagnostics marker and add `steam-award-observer.enabled`
in the same data directory before launch. On the first readable snapshot for
the verified legacy DLL and Zombies app, the worker requests registration of
three ordinary Steam callbacks. Remove the second marker and restart to disable.

- `UserStatsReceived result=N`: retrieval notification.
- `UserStatsStored result=N`: storage notification (1 is OK, other values
  are Steam EResult codes; not necessarily proof of a new award).
- `UserAchievementStored`: either zero-progress stored notification or
  progress notification. Neither alone proves server-side synchronization.

This observer does not intercept SetAchievement or StoreStats, see their
immediate return values, request stats, write stats, pump callbacks, or change
eligibility or enforcement. Absence of a notification cannot prove absence
of a call, especially before registration, when offline or after shutdown.
It does not log user IDs or achievement names. Registration is requested once
from the diagnostic worker; legacy thread compatibility is not established.
The existing module has no explicit teardown, so the observers and module
remain resident until the process exits. This is an opt-in experiment, not
production support; stop and remove the marker if instability occurs.
A controlled test on an authorized, unmodified game session remains the
appropriate reference for native award behavior.

Historical callback layouts: [CCallback.h](https://github.com/SteamRE/open-steamworks/blob/master/Open%20Steamworks/CCallback.h)
and [UserStatsCommon.h](https://github.com/SteamRE/open-steamworks/blob/master/Open%20Steamworks/UserStatsCommon.h).

## Controlled callback test

The December 4 live session requested callback registration and read 50/50
achievement states, all locked. No relevant notifications appeared in the
game log; the Steam client reported no upload needed on exit. Registration
returning does not establish successful dispatch.

The standalone `steam_achievement_diagnostics_tests` executable now invokes
the same observer template through its callback base using an in-process
fake dispatcher. It checks the callback sizes, both virtual Run overloads,
application filtering, null input, error notifications, and progress/storage
classification. No Steam client, game process, real registration or writes
are involved. Run:

```powershell
cmake --build build --config Release --target steam_achievement_diagnostics_tests
ctest --test-dir build -C Release -R "^steam_achievement_diagnostics$" -V
```

Passing establishes local observer behavior, not binary compatibility with
Steam's actual dispatcher, successful real registration, or eligibility for
awards. A supported live reference requires an authorized Steamworks SDK
sample or developer-owned test application. Compare its ordinary callback
registration and dispatch using the official SDK, not modifications to a
restricted game session. Do not award or reset any production achievements
as part of this validation. Keep the draft experimental until independently
reviewed.

## Live SDK reference (separate executable)

The Windows mock tests passed 9/9, including simulated callback dispatch.
The next optional diagnostic uses Valve's official SDK and its Spacewar
example application (480), in an independent Win32 console program.
It uses the SDK's own CCallResult and callback pump to read current-player
counts and global achievement percentages. It never writes user stats or
awards achievements, never loads BO2, and does not use the legacy observer.
It stops if initialization, sample access, or online sign-in fails.

Download the SDK from [Valve's SDK page](https://partner.steamgames.com/doc/sdk)
if you have access, and extract it outside the game folder. With the SDK
root pointing at its extracted `sdk` directory, run from this repository:

```powershell
cmake -S tools/steamworks-reference -B build/steamworks-reference -A Win32 "-DSTEAMWORKS_SDK_ROOT=C:/steamworks/sdk"
cmake --build build/steamworks-reference --config Release
Push-Location build/steamworks-reference/Release
.\steamworks_reference.exe
Pop-Location
```

Use the SDK's supplied sample context only. Steam must be running online.
Do not copy this test, its DLL or sample appid file into a game directory.
No normal BO2 build or packaging step is required. The reference is not part
of the default build, CTest suite, or release packaging. This diagnostic
uses a modern SDK, so successful delivery does not establish the old
BO2 callback ABI, game eligibility, or achievement synchronization.
If SDK access is unavailable, record that limitation rather than substituting
unofficial binaries or altering Steam's restrictions.

See [Valve's Spacewar example](https://partner.steamgames.com/doc/sdk/api/example)
and [Steamworks API overview](https://partner.steamgames.com/doc/sdk/api).

### Live reference result (December 4)

The first Windows run initialized AppID 480 online and delivered both asynchronous call results without I/O errors. Current player count succeeded; global achievement percentages did not meet the success check. SDK payload sizes of 24, 16 and 152 bytes matched the legacy layout assumptions but do not prove full ABI compatibility. The reference now logs raw EResult and game ID when available, plus separate delivery indicators. Rebuild just the standalone tool. No game binaries, account restrictions or achievement state are changed. The sample's global stats result does not establish the cause of BO2's offline achievement behavior.

### Reference retest

A subsequent Windows reference run reported AppID 480 online, both callbacks
delivered, EResult 1, matching game ID 480, and zero I/O failures. Both
reference requests succeeded. The earlier unsuccessful percentages result
was not reproduced; its exact cause remains unknown. The modern SDK
reference is complete. The legacy observer's actual dispatch remains
unverified.

## Unmodified local-game comparison

Before further implementation, establish what BO2 itself does in its
permitted built-in Local mode, without the offline launcher or injected
module. Use the original Steam installation and the normal Steam launch
path. Do not attempt to enter restricted matchmaking or override a refusal.
If Local mode is unavailable, record that limitation and stop.

1. Exit the game and offline launcher. Use Steam Offline Mode for the
   comparison with the previous offline test.
2. Record the start time with `$start = Get-Date`.
3. Launch normally through Steam. If offered, choose built-in Local,
   TranZit, Original difficulty. Attempt the same Denizen challenge through
   normal gameplay. Do not use mods, consoles or achievement-writing tools.
4. Exit normally. Return Steam to Online Mode, note the profile achievement
   count and record `$end = Get-Date`.
5. From the repository run the read-only log summary:

   ```powershell
   .\tools\summarize-steam-stats.ps1 -Start $start -End $end
   ```

The optional `-LogPath` parameter accepts the actual Steam stats log
location if the default installation path differs. Only timestamps and
predefined categories are printed; unrelated apps and raw log contents
are not included. The script does not write files or change Steam state.

This is a comparison, not an exact equivalent of the mod's local-backend
session: built-in Local mode may have different achievement eligibility.
A successful native unlock would show that particular supported mode can
award it. An unsuccessful native test would not isolate VAC, offline
eligibility, game logic, or client storage as the cause. Do not infer that
a server restriction should be circumvented. If a baseline is unavailable
or both tests fail, report achievement support as unverified rather than
ship an unlock implementation.
