#include "NetUtils.hpp"
#include "Utils.hpp"
#include "../Constants.hpp"
#include <Geode/Enums.hpp>
#include <Geode/Geode.hpp>
#include <Geode/binding/GauntletNode.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GameManager.hpp>
#include <Geode/binding/GameStatsManager.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/GJMapPack.hpp>
#include <algorithm>

using namespace geode::prelude;

namespace Utils {
    std::vector<GauntletType> getGauntletsForLevel(int levelID) {
        auto packs = GameLevelManager::sharedState()->m_savedGauntlets;
        std::vector<GauntletType> gauntlets;

        for (auto [key, pack] : CCDictionaryExt<std::string_view, GJMapPack*, false>(packs)) {
            if (!pack->m_levels) continue;

            for (auto level : CCArrayExt<CCString*>(pack->m_levels)) {
                if (level->intValue() == levelID) {
                    gauntlets.push_back(static_cast<GauntletType>(pack->m_packID));
                    break;
                }
            }
        }

        std::ranges::sort(gauntlets); // present available gauntlets in the same order they're shown in the game
        return gauntlets;
    }

    CCSprite* createRecallPlaySprite() {
        auto sprite = CCSprite::createWithSpriteFrameName("GJ_playBtn2_001.png");
        sprite->setScale(0.4f);
        return sprite;
    }

    std::string getRecallChestSpriteName(LevelCategory category) {
        return category == LevelCategory::Gauntlet ? "chest_02_02_001.png" : "chest_03_02_001.png";
    }

    CCRect getSpriteVisibleBounds(CCSprite* sprite) {
        auto const& quad = sprite->getQuad();
        return {quad.bl.vertices.x, quad.bl.vertices.y,
            quad.br.vertices.x - quad.bl.vertices.x,
            quad.tl.vertices.y - quad.bl.vertices.y};
    }

    std::vector<RecallOption> getAvailableRecallOptions(GJGameLevel* level) {
        std::vector<RecallOption> options;
        if (!level) return options;
        int levelID = level->m_levelID.value();
        int currentTimedID = level->m_dailyID.value();
        if (currentTimedID > 0 || level->m_gauntletLevel) {
            options.push_back({LevelCategory::Default});
        }
        auto const& recalls = NetUtils::getSafeRecallEntries();
        auto found = recalls.find(levelID);
        if (found != recalls.end()) {
            for (auto category : {LevelCategory::Daily, LevelCategory::Weekly, LevelCategory::Event}) {
                for (auto const& entry : found->second) {
                    if (entry.levelCategory == category && entry.timedID != currentTimedID) {
                        options.push_back({category, entry.timedID});
                    }
                }
            }
        }
        if (!level->m_gauntletLevel) {
            for (auto gauntlet : getGauntletsForLevel(levelID)) {
                options.push_back({LevelCategory::Gauntlet, 0, gauntlet});
            }
        }
        std::erase_if(options, [levelID](auto const& option) {
            return NetUtils::isReplayIgnored(levelID, option.category);
        });
        return options;
    }

    bool hasClaimableChest(RecallOption const& option) {
        auto stats = GameStatsManager::sharedState();
        auto manager = GameLevelManager::sharedState();

        // Weekly or Event //
        if (option.category == LevelCategory::Weekly || option.category == LevelCategory::Event) {
            return stats->hasCompletedDailyStars(option.timedID) && !stats->hasCompletedDailyLevel(option.timedID);
        }

        // Gauntlet //
        if (option.category == LevelCategory::Gauntlet && option.gauntlet) {
            int id = static_cast<int>(*option.gauntlet);
            auto pack = static_cast<GJMapPack*>(manager->m_savedGauntlets->objectForKey(manager->getGauntletKey(id)));
            bool isValidGauntlet = pack && pack->m_levels && pack->m_levels->count() > 0;
            bool gauntletRewardExists = stats->getRewardForSpecialChest(stats->getGauntletRewardKey(id));
            if (!isValidGauntlet || !gauntletRewardExists || stats->isGauntletChestUnlocked(id)) return false;

            for (auto entry : CCArrayExt<CCString*>(pack->m_levels)) {
                if (!stats->hasCompletedGauntletLevel(entry->intValue())) return false;
            }

            return true;
        }

        // Daily levels have no chest //
        return false;
    }

    std::optional<RecallOption> getFirstUnclaimedRecallChest(GJGameLevel* level) {
        if (!level) return std::nullopt;

        // The opened level variant takes precedence over the others //
        int timedID = level->m_dailyID.value();
        if (timedID > WEEKLY_TIMED_ID_OFFSET) { // weekly or event
            RecallOption current{
                timedID > EVENT_TIMED_ID_OFFSET ? LevelCategory::Event : LevelCategory::Weekly,
                timedID
            };
            if (hasClaimableChest(current)) return current;
        }

        if (level->m_gauntletLevel) { // gauntlet
            auto gauntlets = getGauntletsForLevel(level->m_levelID.value());
            auto currentGauntlet = static_cast<GauntletType>(GameManager::sharedState()->m_currentGauntlet);
            if (std::ranges::find(gauntlets, currentGauntlet) != gauntlets.end()) {
                RecallOption option{LevelCategory::Gauntlet, 0, currentGauntlet};
                if (hasClaimableChest(option)) return option;
            }
        }

        // Check other replay variants if opened doesn't have a claimable chest //
        for (auto const& option : getAvailableRecallOptions(level)) {
            if (hasClaimableChest(option)) return option;
        }

        return std::nullopt;
    }

    std::string getRecallSpriteName(GJGameLevel* sourceLevel, LevelCategory category, std::optional<GauntletType> gauntlet) {
        if (category == LevelCategory::Gauntlet || category == LevelCategory::Default) {
            CCSpriteFrameCache::sharedSpriteFrameCache()->addSpriteFramesWithFile("GauntletSheet.plist");
        }
        if (category == LevelCategory::Gauntlet) {
            return isGauntletRecallUnlocked(sourceLevel, gauntlet.value())
                ? GauntletNode::frameForType(*gauntlet)
                : UNDISCOVERED_GAUNTLET_SPRITE;
        }
        return LEVEL_CATEGORY_TO_SPRITE.at(category);
    }

    TimedRecallAccess getTimedRecallAccess(int timedID) {
        if (timedID <= 0) return TimedRecallAccess::Unavailable;

        auto manager = GameLevelManager::sharedState();
        int offset = timedID > EVENT_TIMED_ID_OFFSET ? EVENT_TIMED_ID_OFFSET :
            timedID > WEEKLY_TIMED_ID_OFFSET ? WEEKLY_TIMED_ID_OFFSET : DAILY_TIMED_ID_OFFSET;
        auto type =
            offset == EVENT_TIMED_ID_OFFSET ? GJTimedLevelType::Event
            : offset == WEEKLY_TIMED_ID_OFFSET ? GJTimedLevelType::Weekly
            : GJTimedLevelType::Daily;
        int activeID = manager->getActiveDailyID(type);
        if (activeID == timedID) return TimedRecallAccess::Playable;

        auto stats = GameStatsManager::sharedState();
        int currentID = offset == EVENT_TIMED_ID_OFFSET ? manager->m_currentEventID :
            offset == WEEKLY_TIMED_ID_OFFSET ? manager->m_currentWeeklyID : manager->m_currentDailyID;
        if (currentID > 0 && currentID <= TIMED_ID_RANGE_SIZE) currentID += offset;
        currentID = std::max(currentID, NetUtils::getFetchedCurrentTimedID(type));
        if (currentID == timedID) {
            // The timed popup saves the previously downloaded level until it is skipped or claimed //
            if (activeID > offset && activeID < timedID && manager->getSavedDailyLevel(activeID) && !stats->hasCompletedDailyLevel(activeID)) {
                return TimedRecallAccess::RequiresSkip;
            }

            return TimedRecallAccess::Playable;
        }

        return stats->isDailyRecall(timedID) || stats->hasCompletedDailyStars(timedID)
            ? TimedRecallAccess::Playable : TimedRecallAccess::RequiresKeys;
    }

    bool unlockTimedRecall(int timedID) {
        auto access = getTimedRecallAccess(timedID);
        if (access == TimedRecallAccess::Playable) return true;
        if (access != TimedRecallAccess::RequiresKeys) return false;

        auto stats = GameStatsManager::sharedState();
        int price = GameStatsManager::dailyRecallPrice(timedID);
        auto keyStat = std::to_string(static_cast<int>(StatKey::Keys));
        int keys = stats->getStat(keyStat.c_str());
        if (keys < price) return false;
        // Match the game's recall purchase; unlockDailyRecall has no Windows binding.
        stats->setStat(keyStat.c_str(), keys - price);
        stats->m_unlockedTimelyLevels->setObject(
            CCString::createWithFormat("%i", price), std::to_string(timedID));
        return true;
    }

    bool isGauntletRecallUnlocked(GJGameLevel* sourceLevel, GauntletType gauntlet) {
        if (!sourceLevel) return false;
        auto stats = GameStatsManager::sharedState();
        // Match GauntletSelectLayer's actual gates; isGauntletUnlocked is a stub //
        if (gauntlet == GauntletType::Chaos && !GameManager::sharedState()->getUGV(CHAOS_GAUNTLET_KEY_POSSESSED)) return false;
        if (gauntlet == GauntletType::Demon && !stats->isItemUnlocked(UnlockType::GJItem, DEMON_GAUNTLET_KEY_ITEM_ID)) return false;

        int levelID = sourceLevel->m_levelID.value();
        // A clear means this variant is never locked //
        if (isRecallVariantCompleted(levelID, LevelCategory::Gauntlet)) return true;

        auto manager = GameLevelManager::sharedState();
        auto key = manager->getGauntletKey(static_cast<int>(gauntlet));
        auto pack = static_cast<GJMapPack*>(manager->m_savedGauntlets->objectForKey(key));
        if (!pack || !pack->m_levels) return false;

        for (auto level : CCArrayExt<CCString*>(pack->m_levels)) {
            int id = level->intValue();
            if (id == levelID) return true;
            if (!isRecallVariantCompleted(id, LevelCategory::Gauntlet)) return false;
        }
        return false;
    }

    bool isRecallVariantCompleted(int levelID, LevelCategory category, int timedID) {
        auto stats = GameStatsManager::sharedState();
        switch (category) {
            case LevelCategory::Daily:
            case LevelCategory::Weekly:
            case LevelCategory::Event:
                return timedID > 0 && stats->hasCompletedDailyStars(timedID);
            case LevelCategory::Gauntlet:
                return stats->hasCompletedGauntletLevel(levelID);
            case LevelCategory::Default:
                return stats->hasCompletedOnlineLevel(levelID);
        }
        return false;
    }

    bool hasUncompletedRecalls(GJGameLevel* level) {
        if (!level) return false;
        auto options = getAvailableRecallOptions(level);
        return std::any_of(options.begin(), options.end(), [level](auto const& option) {
            return !isRecallVariantCompleted(level->m_levelID.value(), option.category, option.timedID);
        });
    }

    int getRecallProgress(GJGameLevel* sourceLevel, LevelCategory category, int timedID) {
        bool isTimed = category == LevelCategory::Daily || category == LevelCategory::Weekly ||
            category == LevelCategory::Event;
        if (isTimed && timedID <= 0) return 0;
        if (!sourceLevel) return 0;
        if (isRecallVariantCompleted(sourceLevel->m_levelID.value(), category, timedID)) return 100;

        int levelID = sourceLevel->m_levelID.value();
        auto manager = GameLevelManager::sharedState();
        GJGameLevel* saved = isTimed ? manager->getSavedDailyLevel(timedID) :
            category == LevelCategory::Gauntlet ? manager->getSavedGauntletLevel(levelID) :
            manager->getSavedLevel(levelID);
        auto matchesVariant = [&](GJGameLevel* level) {
            if (!level || level->m_levelID.value() != levelID) return false;
            if (isTimed) return level->m_dailyID.value() == timedID && !level->m_gauntletLevel;
            return level->m_dailyID.value() == 0 &&
                level->m_gauntletLevel == (category == LevelCategory::Gauntlet);
        };

        int progress = 0;
        if (matchesVariant(saved)) progress = saved->m_normalPercent.value();
        if (matchesVariant(sourceLevel)) progress = std::max(progress, sourceLevel->m_normalPercent.value());
        return std::clamp(progress, 0, 100);
    }
}
