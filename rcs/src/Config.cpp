#ifdef SKYRIMVR
#    include <unordered_set>
#endif
#include "Config.h"

namespace rcs::config
{
    namespace
    {
        struct ConfigReadOptions : glz::opts
        {
            bool validate_utf8 = false;
        };
    }

    bool ConfigProcessor::Run()
    {
        // check initialization
        if (!adder.IsInitialized()) {
            logs::error("HeadPartFormIdListAdder is not initialized"sv);
            return false;
        }
        if (!formCache.dataHandler) {
            logs::error("Data handler is not initialized"sv);
            return false;
        }
        // list and process config files
        auto files = ListConfigFiles(configDir);
        if (files.empty()) {
            logs::warn("{} does not exist or contains no config files"sv, configDir.string());
        }
        for (const auto& path : files) {
            ProcessRaceConfigFile(path);
        }
        for (const auto& path : ListConfigFiles(configDir / "config")) {
            ProcessPluginConfigFile(path);
        }
        // vanilla game config entries
        logs::info("DEFAULT:"sv);
        ProcessAlternateForms(
            { "WerewolfBeastRace"sv,
                "DLC1VampireBeastRace"sv,
                "DLC2WerebearBeastRace"sv });
        ProcessGetRaceExclusions({
            {
                .functions = {
                    { "CompanionsHousekeepingScript"sv, "PlayerJoin"sv, {} },
                    { "PlayerVampireQuestScript"sv, "VampireChange"sv, {} },
                    { "PlayerVampireQuestScript"sv, "VampireCure"sv, {} },
                },
                .unlessProxyMatches = {
#define X(RACE) #RACE "RaceVampire"sv,
                    VANILLA_RACES
#undef X
                },
            },
        });
        return true;
    }

    std::vector<std::filesystem::path> ConfigProcessor::ListConfigFiles(const std::filesystem::path& directory)
    {
        std::vector<std::filesystem::path> result{};
        if (!std::filesystem::exists(directory)) {
            return result;
        }
        // there should not be that many config files
        result.reserve(4);
        for (const auto& entry : std::filesystem::directory_iterator(directory)) {
            if (!entry.is_regular_file()) {
                continue;
            }
            const auto  ext = entry.path().extension();
            const auto& native = ext.native();
            if (native.size() == 5 &&
                native[0] == L'.' &&
                (native[1] == L'j' || native[1] == L'J') &&
                (native[2] == L's' || native[2] == L'S') &&
                (native[3] == L'o' || native[3] == L'O') &&
                (native[4] == L'n' || native[4] == L'N')) {
                result.emplace_back(entry.path());
            }
        }
        // sort files in descending order to have higher priority files processed first
        std::ranges::sort(result, std::ranges::greater{});
        return result;
    }

    void ConfigProcessor::ProcessPluginConfigFile(const std::filesystem::path& path)
    {
        const auto filename{ path.filename().string() };
        logs::info("{}:"sv, filename);

        configBuffer.clear();
        RawPluginConfigFileContent content{};
        if (const auto ec = glz::read_file_json<ConfigReadOptions{}>(content, path.string(), configBuffer);
            ec) {
            logs::error("Failed to read config/{}: {}"sv,
                filename, glz::format_error(ec, configBuffer));
            return;
        }
        const auto& settings = content.settings;
        if (!settings.alternateForms.empty()) {
            ProcessAlternateForms(settings.alternateForms);
        }
        if (!settings.getRaceExclusions.empty()) {
            ProcessGetRaceExclusions(settings.getRaceExclusions);
        }
    }

    void ConfigProcessor::ProcessAlternateForms(const std::vector<std::string_view>& forms)
    {
        for (const auto& form : forms) {
            const auto* race = LookupRace(form);
            logs::info("\t[Alternate Form]: {}"sv, form);
            if (!race) {
                logs::warn("\t\t[SKIP] Form {} not found"sv, form);
                continue;
            }
            manager::AddAlternateForm(race);
        }
    }

    void ConfigProcessor::ProcessGetRaceExclusions(const std::vector<RawGetRaceExclusion>& exclusions)
    {
        for (const auto& raw : exclusions | std::views::reverse) {
            std::unordered_set<const RE::TESRace*> unlessProxyMatches{};
            if (!raw.unlessProxyMatches.empty()) {
                unlessProxyMatches.reserve(raw.unlessProxyMatches.size());
                for (const auto& form : raw.unlessProxyMatches) {
                    const auto* race = LookupRace(form);
                    if (!race) {
                        logs::warn("\t[GetRace Exclusion] Proxy race {} not found"sv, form);
                        continue;
                    }
                    unlessProxyMatches.emplace(race);
                }
                // in case all races not resolved
                if (unlessProxyMatches.empty()) {
                    continue;
                }
            }
            std::vector<std::size_t> unlessGroups{};
            if (!unlessProxyMatches.empty()) {
                std::size_t matchedGroupOffset = manager::races.size();
                for (std::size_t i = 0; i < manager::races.size(); i++) {
                    const auto& record = manager::races[i];
                    if (matchedGroupOffset == record.offset) {
                        continue;
                    }
                    if (unlessProxyMatches.contains(record.proxy ? record.proxy : record.race)) {
                        unlessGroups.emplace_back(record.offset);
                        matchedGroupOffset = record.offset;
                    }
                }
            }
            for (const auto& exclusion : raw.functions) {
                if (exclusion.state.empty()) {
                    logs::info("\t[GetRace Exclusion]: {}::{}"sv,
                        exclusion.script, exclusion.function);
                } else {
                    logs::info("\t[GetRace Exclusion]: {}::{} [{}]"sv,
                        exclusion.script, exclusion.function, exclusion.state);
                }

                const RE::BSFixedString scriptName{ std::string{ exclusion.script } };
                auto&                   functions = manager::getRaceExclusions.try_emplace(scriptName).first->second;
                manager::FunctionKey    key{
                    RE::BSFixedString{ std::string{ exclusion.function } },  // name
                    RE::BSFixedString{ std::string{ exclusion.state } }      // state
                };
                if (!functions.try_emplace(std::move(key), unlessGroups).second) {
                    logs::warn("\t\t[SKIP] Function already excluded by another config"sv);
                    continue;
                }
            }
        }
    }

    void ConfigProcessor::ProcessRaceConfigFile(const std::filesystem::path& path)
    {
        const auto filename{ path.filename().string() };
        logs::info("{}:"sv, filename);

        configBuffer.clear();
        RawRaceConfigFileContent content{};
        if (const auto ec = glz::read_file_json<ConfigReadOptions{}>(content, path.string(), configBuffer);
            ec) {
            logs::error("Failed to read {}: {}"sv,
                filename, glz::format_error(ec, configBuffer));
            return;
        }
        ProcessRaceConfigEntries(filename, content.entries);
    }

    void ConfigProcessor::ProcessRaceConfigEntries(std::string_view filename, const std::vector<RawConfigEntry>& entries)
    {
        for (const auto& [entryName, raceString, variantStrings] :
            entries | std::views::reverse) {
            logs::info("\t[{}]: {} "sv, entryName, raceString.form);

            // Resolve races and reject duplicates.
            auto* race = LookupRace(raceString.form);
            if (!race) {
                logs::warn("\t\t[SKIP] Race not found"sv);
                continue;
            }
            if (const auto it = visitedRaces.find(race); it != visitedRaces.end()) {
                logs::warn("\t\t[SKIP] Race already used in {}"sv, it->second);
                continue;
            }
            std::string_view loc{ entryInfoPool.emplace_back(std::format("{}:{}"sv, filename, entryName)) };
            visitedRaces.emplace(race, loc);

            auto entry = ConfigEntry{
                .race = ParseRaceProxy(raceString, race),
                .variants = {}
            };

            entry.variants.reserve(variantStrings.size());
            for (const auto& raw : variantStrings) {
                logs::info("\t\t[Variant] {}"sv, raw.form);
                auto* variantRace = LookupRace(raw.form);
                if (!variantRace) {
                    logs::warn("\t\t\t[SKIP] Variant race not found"sv);
                    continue;
                }
                if (const auto it = visitedRaces.find(variantRace); it != visitedRaces.end()) {
                    logs::warn("\t\t\t[SKIP] Variant race already used in {}"sv, it->second);
                    continue;
                }
                auto variant = ParseRaceProxy(raw, variantRace);
                if (variant.proxy &&
                    (variant.proxy == entry.race.proxy ||
                        std::ranges::contains(entry.variants, variant.proxy, &RaceProxy::proxy))) {
                    logs::warn("\t\t\t[SKIP] Duplicate proxy in same race group"sv);
                    continue;
                }
                visitedRaces.emplace(variantRace, loc);
                entry.variants.emplace_back(std::move(variant));
            }

            // apply
            const auto offset = manager::races.size();
            ApplyRaceProxy(std::move(entry.race), offset);
            for (auto& variant : entry.variants) {
                ApplyRaceProxy(std::move(variant), offset);
            }
        }
    }

    auto ConfigProcessor::ParseRaceProxy(const RawRaceProxy& raw, RE::TESRace* race) -> RaceProxy
    {
        RaceProxy result{
            .form = race,
            .proxy{},
            .conditionProxies{},
            .armor = {
                .race = LookupRace(raw.armor.race),
                .overrides{} },
            .headPart = raw.headPart,
        };
        // race proxy
        if (const auto* proxy = LookupRace(raw.proxy); proxy != race) {
            result.proxy = proxy;
        }
        result.conditionProxies.reserve(raw.conditionProxies.size());
        for (const auto& form : raw.conditionProxies) {
            if (const auto* raceProxy = LookupRace(form);
                raceProxy && raceProxy != race) {
                result.conditionProxies.emplace_back(raceProxy);
            }
        }
        // race armor proxy
        if (!raw.armor.overrides.empty()) {
            auto& overrides = result.armor.overrides;
            // reserve space to avoid multiple allocations; similar to allocating all at once and then resizing
            // refer to: https://godbolt.org/z/T9za7v1cb
            overrides.reserve(raw.armor.overrides.size());
            using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
            for (const auto& [slots, form] : raw.armor.overrides) {
                if (const auto* proxy = LookupRace(form)) {
                    overrides.emplace_back(proxy, static_cast<Slot>(slots.value));
                }
            }
        }
        return result;
    }

    RE::TESRace* ConfigProcessor::LookupRace(const std::string_view form)
    {
        return form.empty() ? nullptr : form::LookupCachedForm(form, formCache);
    }

    void ConfigProcessor::ApplyRaceProxy(RaceProxy&& proxy, std::size_t offset) const
    {
        manager::EmplaceRaceProxy(proxy.form, proxy.proxy, offset);
        manager::EmplaceConditionProxies(proxy.form, std::move(proxy.conditionProxies));

        if (auto* armorRace = proxy.armor.race) {
            proxy.form->armorParentRace = armorRace;
        }
        manager::EmplaceArmorOverrides(proxy.form, std::move(proxy.armor.overrides));

        adder.AddRace(proxy.form, proxy.headPart);
    }

    bool ProcessConfigs()
    {
        logs::info("{:*^30}"sv, "CONFIGS"sv);
        ConfigProcessor processor{};
        const auto      start = std::chrono::system_clock::now();
        const auto      result = processor.Run();
        const auto      end = std::chrono::system_clock::now();
        const auto      ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
        logs::info("Processed configs in {}ms"sv, ms);
        manager::LogSummary();
        return result;
    }
}  // namespace rcs::config
