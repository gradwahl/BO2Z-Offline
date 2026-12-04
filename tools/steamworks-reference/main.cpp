// Independent, read-only reference for Valve's Spacewar SDK sample.
// Never load this into another process or copy it into a retail game.
#include <steam/steam_api.h>
#include <chrono>
#include <iostream>
#include <thread>

namespace {
constexpr AppId_t kExampleApp = 480;
struct Session {
    ~Session() { SteamAPI_Shutdown(); }
};
class Reference {
public:
    bool playersDone = false, playersOK = false;
    bool percentagesDone = false, percentagesOK = false;
    bool playersDelivered = false, percentagesDelivered = false;
    bool Start() {
        const auto players = SteamUserStats()->GetNumberOfCurrentPlayers();
        const auto percentages = SteamUserStats()->RequestGlobalAchievementPercentages();
        if (players != k_uAPICallInvalid)
            playersResult.Set(players, this, &Reference::OnPlayers);
        else {
            playersDone = true;
            std::cout << "players request unavailable\n";
        }
        if (percentages != k_uAPICallInvalid)
            percentagesResult.Set(percentages, this, &Reference::OnPercentages);
        else {
            percentagesDone = true;
            std::cout << "global percentages request unavailable\n";
        }
        return !playersDone || !percentagesDone;
    }
private:
    CCallResult<Reference, NumberOfCurrentPlayers_t> playersResult;
    CCallResult<Reference, GlobalAchievementPercentagesReady_t> percentagesResult;
    void OnPlayers(NumberOfCurrentPlayers_t* event, bool ioFailure) {
        playersDone = true;
        playersDelivered = true;
        playersOK = !ioFailure && event && event->m_bSuccess != 0;
        std::cout << "players callback received; success=" << playersOK
                  << " ioFailure=" << ioFailure << '\n';
    }
    void OnPercentages(GlobalAchievementPercentagesReady_t* event, bool ioFailure) {
        percentagesDone = true;
        percentagesDelivered = true;
        percentagesOK = !ioFailure && event && event->m_nGameID == kExampleApp &&
                        event->m_eResult == k_EResultOK;
        std::cout << "global achievement percentages callback received; success="
                  << percentagesOK << " ioFailure=" << ioFailure;
        if (event && !ioFailure) {
            std::cout << " EResult=" << static_cast<int>(event->m_eResult)
                      << " gameID=" << event->m_nGameID
                      << " gameMatches=" << (event->m_nGameID == kExampleApp);
        } else {
            std::cout << " resultPayload=unavailable";
        }
        std::cout << '\n';
    }
};
}
int main() {
    std::cout << "Steamworks read-only reference (Spacewar sample only)\n";
    if (!SteamAPI_Init()) {
        std::cerr << "SteamAPI_Init failed; stop and check official SDK sample access.\n";
        return 1;
    }
    Session session;
    if (!SteamUtils() || SteamUtils()->GetAppID() != kExampleApp ||
        !SteamUser() || !SteamUser()->BLoggedOn() || !SteamUserStats()) {
        std::cerr << "Not an authorized online Spacewar sample context; stopping.\n";
        return 2;
    }
    std::cout << "AppID=480 online=1\n"
              << "SDK payload sizes: received=" << sizeof(UserStatsReceived_t)
              << " stored=" << sizeof(UserStatsStored_t)
              << " achievement=" << sizeof(UserAchievementStored_t) << '\n';
    Reference ref;
    if (!ref.Start()) return 3;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!(ref.playersDone && ref.percentagesDone) &&
           std::chrono::steady_clock::now() < deadline) {
        SteamAPI_RunCallbacks();
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    std::cout << "Delivery: players=" << ref.playersDelivered
              << " percentages=" << ref.percentagesDelivered << '\n';
    std::cout << "Summary: playersSuccess=" << ref.playersOK
              << " percentagesSuccess=" << ref.percentagesOK << '\n';
    return ref.playersOK && ref.percentagesOK ? 0 : 4;
}
