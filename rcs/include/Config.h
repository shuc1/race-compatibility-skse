#pragma once

#include "Form.h"
#include "RaceManager.h"
#include <glaze/json.hpp>

namespace rcs::config
{
    template <class T, std::uint32_t Base, bool AllowScalar>
    struct BitMask
    {
        std::uint32_t value{};
    };

    // json schema integers may also be written as 3e1
    // but...
    using ArmorSlotMask = BitMask<std::uint8_t, 30, false>;
    // using ArmorSlotMask = BitMask<double, 30, false>;

    struct RawConfigEntry
    {
        struct RaceProxy
        {
            struct ArmorProxy
            {
                struct ArmorOverride
                {
                    ArmorSlotMask    slots;
                    std::string_view proxy;
                };

                std::string_view           race;
                std::vector<ArmorOverride> overrides;
            };

            std::string_view              form;
            std::string_view              proxy;
            std::vector<std::string_view> conditionProxies;
            ArmorProxy                    armor;
            std::uint32_t                 headPart{};
        };

        std::string_view       name;
        RaceProxy              race;
        std::vector<RaceProxy> variants;
    };

    struct RawRaceConfigFileContent
    {
        std::vector<RawConfigEntry> entries;
    };

    struct RawGetRaceExclusion
    {
        struct Function
        {
            std::string_view script;
            std::string_view function;
            std::string_view state;
        };

        std::vector<Function>         functions;
        std::vector<std::string_view> unlessProxyMatches;
    };

    struct RawPluginConfigFileContent
    {
        struct Settings
        {
            std::vector<std::string_view>    alternateForms;
            std::vector<RawGetRaceExclusion> getRaceExclusions;
        };

        Settings settings;
    };

    struct ConfigEntry
    {
        struct RaceProxy
        {
            struct ArmorProxy
            {
                RE::TESRace*                        race;
                std::vector<manager::ArmorOverride> overrides;
            };

            RE::TESRace*                    form;
            const RE::TESRace*              proxy;
            std::vector<const RE::TESRace*> conditionProxies;
            ArmorProxy                      armor;
            std::uint32_t                   headPart;
        };

        RaceProxy              race;
        std::vector<RaceProxy> variants;
    };

    class ConfigProcessor
    {
        using RaceFormCache = form::FormCache<RE::TESRace>;
        using RawRaceProxy = RawConfigEntry::RaceProxy;
        using RaceProxy = ConfigEntry::RaceProxy;

    public:
        [[nodiscard]] bool Run();

    private:
        // process
        [[nodiscard]] static std::vector<std::filesystem::path> ListConfigFiles(const std::filesystem::path& directory);
        void                                                    ProcessPluginConfigFile(const std::filesystem::path& path);
        void                                                    ProcessAlternateForms(const std::vector<std::string_view>& forms);
        void                                                    ProcessGetRaceExclusions(const std::vector<RawGetRaceExclusion>& exclusions);
        void                                                    ProcessRaceConfigFile(const std::filesystem::path& path);
        void                                                    ProcessRaceConfigEntries(std::string_view filename, const std::vector<RawConfigEntry>& entries);
        // parse
        RaceProxy    ParseRaceProxy(const RawRaceProxy& raw, RE::TESRace* race);
        RE::TESRace* LookupRace(std::string_view form);
        // apply
        void ApplyRaceProxy(RaceProxy&& proxy, std::size_t offset) const;

        std::filesystem::path                                    configDir{ CONFIG_DIR };
        std::string                                              configBuffer{};  // reused
        manager::headpart::HeadPartFormIdListAdder               adder;
        RaceFormCache                                            formCache;
        std::deque<std::string>                                  entryInfoPool{};  // make sure alive during processing
        std::unordered_map<const RE::TESRace*, std::string_view> visitedRaces{};
    };

    bool ProcessConfigs();
}

namespace glz
{
    struct FirstProxy
    {
        std::string_view value;
    };

    using HeadPartMask = rcs::config::BitMask<rcs::manager::headpart::Type, 0, true>;

    struct InputEntry
    {
        using RaceProxy = rcs::config::RawConfigEntry::RaceProxy;

        std::string_view       name;
        RaceProxy              race;
        std::vector<RaceProxy> variants;
        HeadPartMask           headPart;
    };

    template <>
    struct meta<rcs::manager::headpart::Type>
    {
        using T = rcs::manager::headpart::Type;
        static constexpr auto keys = std::array{
#define X(TYPE) std::string_view{ #TYPE }, std::string_view{ #TYPE "Vampire" },
            HEAD_PART_TYPES
#undef X
        };
        static constexpr auto value = std::array{
#define X(TYPE) T::TYPE, T::TYPE##Vampire,
            HEAD_PART_TYPES
#undef X
        };
    };

    // assumes schema-valid, unescaped json in a contiguous input buffer.
    template <>
    struct from<glz::JSON, FirstProxy>
    {
        template <auto Options>
        static void op(auto& value, glz::is_context auto&& ctx, auto&& it, auto end)
        {
            constexpr auto Opts = glz::ws_handled_off<Options>();
            if constexpr (!glz::check_ws_handled(Options)) {
                if (glz::skip_ws<Opts>(ctx, it, end)) {
                    return;
                }
            }

            ++it;  // '['
            glz::parse<glz::JSON>::op<Opts>(value.value, ctx, it, end);
            if (glz::parse_failed(ctx.error)) {
                return;
            }

            // form cannot contain ']', and ignore all remaining proxies
            it = glz::find_first_of<']'>(it, end);
            if (it == end) [[unlikely]] {
                ctx.error = glz::error_code::unexpected_end;
                return;
            }
            ++it;
        }
    };

    template <class T, std::uint32_t Base, bool AllowScalar>
    struct from<glz::JSON, rcs::config::BitMask<T, Base, AllowScalar>>
    {
        template <auto Options>
        static void op(auto& value, glz::is_context auto&& ctx, auto&& it, auto end)
        {
            constexpr auto Opts = glz::ws_handled_off<Options>();
            constexpr auto ElementOpts = glz::ws_handled<Opts>();
            if constexpr (!glz::check_ws_handled(Options)) {
                if (glz::skip_ws<Opts>(ctx, it, end)) {
                    return;
                }
            }

            value.value = 0u;
            const auto read = [&]() {
                T element{};
                glz::parse<glz::JSON>::op<ElementOpts>(element, ctx, it, end);
                if (glz::parse_failed(ctx.error)) {
                    return false;
                }
                value.value |= std::uint32_t{ 1 } << (static_cast<std::uint32_t>(element) - Base);
                return true;
            };

            if constexpr (AllowScalar) {
                if (*it != '[') {
                    read();
                    return;
                }
            }
            do {
                ++it;  // '[' or ','
                if (glz::skip_ws<Opts>(ctx, it, end) ||
                    !read() ||
                    glz::skip_ws<Opts>(ctx, it, end)) {
                    return;
                }
            } while (*it == ',');
            ++it;  // ']'
        }
    };

    template <>
    struct meta<rcs::config::RawConfigEntry::RaceProxy::ArmorProxy>
    {
        static constexpr auto modify = glz::object(
            "variants", [](auto& config) -> auto& { return config.overrides; });
    };

    template <>
    struct meta<rcs::config::RawConfigEntry::RaceProxy>
    {
        using T = rcs::config::RawConfigEntry::RaceProxy;

        static constexpr auto ReadProxies = [](T& config, FirstProxy input) {
            config.proxy = input.value;
        };

        static constexpr auto ReadHeadPart = [](T& config, HeadPartMask input) {
            config.headPart = input.value;
        };

        static constexpr auto modify = glz::object(
            "proxies", glz::custom<ReadProxies, glz::skip{}>,
            "headPart", glz::custom<ReadHeadPart, glz::skip{}>);
    };

    template <>
    struct meta<InputEntry>
    {
        using T = InputEntry;

        static constexpr auto ReadVampireRace = [](T& config, T::RaceProxy&& race) {
            config.variants.emplace_back(std::move(race));
        };

        static constexpr auto modify = glz::object(
            "vampireRace", glz::custom<ReadVampireRace, glz::skip{}>);
    };

    template <>
    struct from<glz::JSON, rcs::config::RawConfigEntry>
    {
        using T = rcs::config::RawConfigEntry;

        template <auto Opts>
        static void op(T& config, auto&& ctx, auto&& it, auto end)
        {
            InputEntry input{};
            glz::parse<glz::JSON>::op<Opts>(input, ctx, it, end);
            if (glz::parse_failed(ctx.error)) {
                return;
            }

            // A top-level headPart means legacy format
            if (input.headPart.value) {
                input.race.headPart = input.headPart.value;
                if (!input.variants.empty()) {
                    input.variants.front().headPart =
                        input.headPart.value << std::to_underlying(rcs::manager::headpart::Type::ArgonianVampire);
                }
            }
            config = { input.name, std::move(input.race), std::move(input.variants) };
        }
    };

    template <>
    struct meta<rcs::config::RawRaceConfigFileContent>
    {
        using T = rcs::config::RawRaceConfigFileContent;

        static constexpr auto value = glz::object(
            "$schema", glz::skip{},
            rcs::CONFIG_KEY, &T::entries);
    };

    template <>
    struct meta<rcs::config::RawPluginConfigFileContent>
    {
        using T = rcs::config::RawPluginConfigFileContent;

        static constexpr auto value = glz::object(
            "$schema", glz::skip{},
            rcs::CONFIG_KEY, &T::settings);
    };
}
