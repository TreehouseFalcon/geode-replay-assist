#include "NetUtils.hpp"
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/PopupManager.hpp>
#include <Geode/Geode.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>
#include <arc/time/Sleep.hpp>
#include <algorithm>
#include <bitset>
#include <charconv>
#include <string_view>

using namespace geode::prelude;

inline const auto REFUNDED_LEVELS_COUNT_VALUE = "refunded-levels-count";
inline const auto REFUNDED_KEYS_COUNT_VALUE = "refunded-keys-count";

namespace NetUtils {
namespace {
    bool s_safeRecallDataLoaded = false;
    SafeRecallCache s_safeRecallEntries;
    std::vector<matjson::Value> s_ignoredReplays;
    std::bitset<static_cast<size_t>(InitialRecallLoad::Count)> s_settledInitialLoads;

    // Ensure that the expected values in the sheet are actually positive ints //
    std::optional<int> parsePositiveInteger(std::string_view text) {
        if (text.empty() || text.front() < '1' || text.front() > '9') return std::nullopt;

        int value = 0;
        auto last = text.data() + text.size();
        auto [end, error] = std::from_chars(text.data(), last, value);
        if (error != std::errc{} || end != last) return std::nullopt;

        return value;
    }

    // yippee my favorite //
    void refundIgnoredReplays() {
        auto stats = GameStatsManager::sharedState();
        auto mod = Mod::get();
        int ignoredCount = 0;
        int refundedKeysCount = 0;
        auto keyStat = std::to_string(static_cast<int>(StatKey::Keys));
        for (auto const& [levelID, entries] : s_safeRecallEntries) {
            for (auto const& entry : entries) {
                if (!isReplayIgnored(levelID, entry.levelCategory, true)) continue;

                auto timedKey = std::to_string(entry.timedID);
                auto purchase = typeinfo_cast<CCString*>(stats->m_unlockedTimelyLevels->objectForKey(timedKey));
                if (!purchase) continue;
                int refund = std::max(0, purchase->intValue());

                stats->m_unlockedTimelyLevels->removeObjectForKey(timedKey); // remove the flag tracking the unlock
                stats->setStat(keyStat.c_str(), stats->getStat(keyStat.c_str()) + refund); // refund the keys spent
                ignoredCount++;
                refundedKeysCount += refund;

                auto refundKey = fmt::format("refunded-recall-{}-{}", static_cast<int>(entry.levelCategory), levelID);
                mod->setSavedValue(refundKey, true); // log the instance for record keeping

                log::info("Refunded {} keys for ignored recall {}", refund, entry.timedID);
            }
        }

        auto queuedIgnoredCount = ignoredCount + mod->getSavedValue<int>(REFUNDED_LEVELS_COUNT_VALUE);
        auto queuedRefundedKeysCount = refundedKeysCount + mod->getSavedValue<int>(REFUNDED_KEYS_COUNT_VALUE);
        mod->setSavedValue(REFUNDED_LEVELS_COUNT_VALUE, queuedIgnoredCount);
        mod->setSavedValue(REFUNDED_KEYS_COUNT_VALUE, queuedRefundedKeysCount);

        if (queuedRefundedKeysCount > 0) {
            auto popup = ManagedPopup(createQuickPopup("Key Refund", fmt::format(
                "You spent <cl>demon keys</c> unlocking <cy>{}</c> replay variant(s) that are <cr>not accessible</c>.\n"
                "Because of this, you have received a refund for the <cy>{}</c> <cl>demon key(s)</c> that you spent.\n"
                "Your Geometry Dash save and <cy>leaderboard</c> status is still legitimate. <cg>No further action is required.</c>"
            , queuedIgnoredCount, queuedRefundedKeysCount), "OK", nullptr, [mod](FLAlertLayer*, bool) {
                mod->setSavedValue(REFUNDED_LEVELS_COUNT_VALUE, 0);
                mod->setSavedValue(REFUNDED_KEYS_COUNT_VALUE, 0);
            }, false, true));
            popup.setPersistent();
            popup.showQueue();
        }
    }

    void appendSafeRecallRow(std::vector<std::string> const& columns, std::vector<SafeRecallEntry>& entries) {
        /*
            A = name
            D = level ID
            O = exact timed appearance label
        */
        if (columns.size() < 15 || columns[0].empty()) return;
        auto levelID = parsePositiveInteger(columns[3]);
        if (!levelID) return;

        std::string_view label = columns[14];
        LevelCategory category;
        int offset;
        if (label.starts_with("Daily #")) {
            category = LevelCategory::Daily;
            offset = DAILY_TIMED_ID_OFFSET;
            label.remove_prefix(7);
        } else if (label.starts_with("Weekly #")) {
            category = LevelCategory::Weekly;
            offset = WEEKLY_TIMED_ID_OFFSET;
            label.remove_prefix(8);
        } else if (label.starts_with("Event #")) {
            category = LevelCategory::Event;
            offset = EVENT_TIMED_ID_OFFSET;
            label.remove_prefix(7);
        } else {
            return;
        }

        // Reject whitespace, suffixes, signs, leading zeros, and category overflow.
        auto number = parsePositiveInteger(label);
        if (!number || *number > TIMED_ID_RANGE_SIZE) return;
        entries.push_back({columns[0], *levelID, category, offset + *number});
    }

    template <class RowConsumer>
    bool parseCSVRows(std::string_view csv, RowConsumer consumeRow) {
        if (csv.starts_with("\xEF\xBB\xBF")) csv.remove_prefix(3);
        std::vector<std::string> columns;
        std::string field;
        bool quoted = false;
        bool afterQuote = false;

        auto finishField = [&] {
            columns.push_back(std::move(field));
            field.clear();
            afterQuote = false;
        };
        auto finishRow = [&] {
            finishField();
            consumeRow(columns);
            columns.clear();
        };

        for (size_t i = 0; i < csv.size(); ++i) {
            char ch = csv[i];
            if (quoted) {
                if (ch == '"') {
                    if (i + 1 < csv.size() && csv[i + 1] == '"') {
                        field += '"';
                        ++i;
                    } else {
                        quoted = false;
                        afterQuote = true;
                    }
                } else {
                    field += ch;
                }
            } else if (ch == ',') {
                finishField();
            } else if (ch == '\n' || ch == '\r') {
                if (ch == '\r' && i + 1 < csv.size() && csv[i + 1] == '\n') ++i;
                finishRow();
            } else if (afterQuote) {
                return false;
            } else if (ch == '"') {
                if (!field.empty()) return false;
                quoted = true;
            } else {
                field += ch;
            }
        }
        if (quoted) return false;
        if (!columns.empty() || !field.empty() || afterQuote) finishRow();
        return true;
    }

    std::optional<std::vector<SafeRecallEntry>> parseSafeRecallCSV(std::string_view csv) {
        std::vector<SafeRecallEntry> entries;
        if (!parseCSVRows(csv, [&](auto const& columns) { appendSafeRecallRow(columns, entries); })) {
            return std::nullopt;
        }
        return entries;
    }

    void storeSpreadsheetRecallEntries(web::WebResponse const& response) {
        if (!response.ok()) {
            log::warn("The Safe request failed (HTTP {}): {}", response.code(), response.errorMessage());
            return;
        }
        auto text = response.string();
        if (!text) {
            log::warn("could not read The Safe response: {}", text.unwrapErr());
            return;
        }
        auto entries = parseSafeRecallCSV(text.unwrap());
        if (!entries || entries->empty()) {
            log::warn("Safe response contained no valid recall data or invalid CSV");
            return;
        }

        for (auto& entry : *entries) {
            addTimedRecallEntry(std::move(entry));
        }
        s_safeRecallDataLoaded = true;
        log::info("cached {} timed recall rows for {} levels", entries->size(), s_safeRecallEntries.size());
    }

    void loadIgnoredReplays() {
        static async::TaskHolder<web::WebResponse> request;
        request.spawn(web::WebRequest().timeout(asp::Duration::fromSecs(30)).get(IGNORED_REPLAYS_URL),
            [](web::WebResponse response) {
                auto json = response.json();
                if (response.ok() && json && json.unwrap().isArray()) {
                    s_ignoredReplays = json.unwrap().asArray().unwrap();
                } else {
                    log::warn("Could not load ignored replays");
                }
                settleInitialRecallLoad(InitialRecallLoad::IgnoredReplays);
            });
    }

    void loadSafeRecallEntries() {
        static async::TaskHolder<web::WebResponse> request;
        log::info("loading spreadsheet The Safe data");
        auto fetch = web::WebRequest().timeout(asp::Duration::fromSecs(30))
            .param("tqx", "out:csv").param("sheet", "The Safe").param("range", "A:O");
        request.spawn(fetch.get(RECALL_SPREADSHEET_URL), [](web::WebResponse response) {
            storeSpreadsheetRecallEntries(response);
            settleInitialRecallLoad(InitialRecallLoad::Spreadsheet);
        });
    }
}

bool areInitialRecallLoadsSettled() {
    return s_settledInitialLoads.all();
}

void settleInitialRecallLoad(InitialRecallLoad load) {
    auto index = static_cast<size_t>(load);
    if (s_settledInitialLoads.test(index)) return;
    s_settledInitialLoads.set(index);
    if (areInitialRecallLoadsSettled()) refundIgnoredReplays();
    InitialRecallLoadSettledEvent().send();
}

void addTimedRecallEntry(SafeRecallEntry entry) {
    auto& entries = s_safeRecallEntries[entry.levelID];
    auto existing = std::ranges::find(entries, entry.timedID, &SafeRecallEntry::timedID);
    if (existing == entries.end()) {
        entries.push_back(std::move(entry));
    }
}

SafeRecallCache const& getSafeRecallEntries() {
    return s_safeRecallEntries;
}

bool isSafeRecallDataLoaded() {
    return s_safeRecallDataLoaded;
}

bool isReplayIgnored(int levelID, LevelCategory category, bool refundKeysOnly) {
    static const std::map<LevelCategory, std::string> types = {
        {LevelCategory::Daily, "daily"},
        {LevelCategory::Weekly, "weekly"},
        {LevelCategory::Event, "event"},
        {LevelCategory::Gauntlet, "gauntlet"},
        {LevelCategory::Default, "default"}
    };
    auto id = std::to_string(levelID);
    return std::ranges::any_of(s_ignoredReplays, [&](auto const& item) {
        if (refundKeysOnly) {
            bool refundKeys = item["refund_keys"].asBool().unwrapOr(false);
            if (!refundKeys) return false;
        }
        return item["type"].asString().unwrapOr("") == types.at(category) &&
            item["level_id"].asString().unwrapOr("") == id;
    });
}

std::optional<int> getTimedIDForLevel(int levelID, std::optional<LevelCategory> category) {
    auto found = s_safeRecallEntries.find(levelID);
    if (found == s_safeRecallEntries.end()) return std::nullopt;

    std::optional<int> result;
    for (auto const& entry : found->second) {
        if (category && entry.levelCategory != *category) continue;
        if (!category && result && *result != entry.timedID) {
            return std::nullopt;
        }
        if (!result || entry.timedID > *result) result = entry.timedID;
    }
    return result;
}

$on_mod(Loaded) {
    queueInMainThread([] {
        loadSafeRecallEntries();
        loadIgnoredReplays();
        loadGauntletRecallEntries();
        loadRecentTimedRecallEntries();
    });
}

}
