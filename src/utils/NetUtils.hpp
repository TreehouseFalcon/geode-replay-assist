#pragma once
#include "../Constants.hpp"
#include <Geode/Enums.hpp>
#include <Geode/loader/Event.hpp>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace NetUtils {
struct SafeRecallEntry {
    std::string levelName;
    int levelID;
    LevelCategory levelCategory;
    int timedID; // appearance number plus its category offset
};

// Populated asynchronously on mod load. Access from main thread. //
using SafeRecallCache = std::unordered_map<int, std::vector<SafeRecallEntry>>;

enum class InitialRecallLoad {
    Spreadsheet,
    IgnoredReplays,
    Gauntlets,
    DailyVault,
    WeeklyVault,
    EventVault,
    DailyCurrentLevel,
    WeeklyCurrentLevel,
    EventCurrentLevel,
    Count, // this should always be last to size the bitset
};

struct InitialRecallLoadSettledEvent : geode::Event<InitialRecallLoadSettledEvent, bool()> {};

struct OnlineLevelSearchFinishedEvent : geode::Event<OnlineLevelSearchFinishedEvent, bool(), std::string> {
    using Event::Event;
};

bool areInitialRecallLoadsSettled();
void settleInitialRecallLoad(InitialRecallLoad load);

void loadGauntletRecallEntries();
void loadRecentTimedRecallEntries();
int getFetchedCurrentTimedID(GJTimedLevelType type);
void addTimedRecallEntry(SafeRecallEntry entry);
SafeRecallCache const& getSafeRecallEntries();
bool isSafeRecallDataLoaded();
bool isReplayIgnored(int levelID, LevelCategory category, bool refundKeysOnly = false);
std::optional<int> getTimedIDForLevel(int levelID, std::optional<LevelCategory> category = std::nullopt);

}
